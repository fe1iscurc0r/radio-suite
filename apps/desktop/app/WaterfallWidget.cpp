// SPDX-License-Identifier: AGPL-3.0-or-later
#include "app/WaterfallWidget.h"
#include "app/i18n.h"

#include "app/spectrum_axis.h"
#include "ui_common/theme.h"

#include <QColor>
#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <QSurfaceFormat>
#include <QWheelEvent>
#include <algorithm>
#include <cstring>

// GLES2 头文件没有 R8/RED 常量（GLES3 与桌面 GL 才有）：按上下文能力选纹理格式
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_RED
#define GL_RED 0x1903
#endif
#ifndef GL_LUMINANCE
#define GL_LUMINANCE 0x1909
#endif

namespace {

const char* kQuadVert = R"GLSL(
attribute vec2 aPos;
varying vec2 vUv;
void main() {
  vUv = vec2(aPos.x * 0.5 + 0.5, aPos.y * 0.5 + 0.5);
  gl_Position = vec4(aPos, 0.0, 1.0);
}
)GLSL";

// GLES 的片元着色器没有默认 float 精度，不声明会直接编译失败（桌面 GL 无此要求）
const char* kWaterfallFrag = R"GLSL(
#ifdef GL_ES
precision mediump float;
#endif
uniform sampler2D uTex;
uniform sampler2D uLut;  // 256×1 色标 LUT（app/waterfall_colormap 生成）
uniform float uRowOff;   // 环形纹理：屏幕底边对应的归一化行号
uniform float uX0;       // 显示缩放：屏幕左缘对应的归一化列（0..1）
uniform float uX1;       // 显示缩放：屏幕右缘对应的归一化列
varying vec2 vUv;
void main() {
  float u = mix(uX0, uX1, vUv.x);
  float t = texture2D(uTex, vec2(u, fract(uRowOff + vUv.y))).r;
  gl_FragColor = vec4(texture2D(uLut, vec2(t, 0.5)).rgb, 1.0);
}
)GLSL";

const char* kLineVert = R"GLSL(
attribute vec2 aPos;
void main() { gl_Position = vec4(aPos, 0.0, 1.0); }
)GLSL";

const char* kLineFrag = R"GLSL(
#ifdef GL_ES
precision mediump float;
#endif
uniform vec4 uColor;
void main() { gl_FragColor = uColor; }
)GLSL";

}  // namespace

WaterfallWidget::WaterfallWidget(QWidget* parent) : QOpenGLWidget(parent) {
  setMouseTracking(true);  // 光标读数需要未按键的 hover
  row_.assign(kTexW, 0);
  line_db_.assign(kTexW, db_floor_);
  peak_db_.assign(kTexW, db_floor_);
  line_verts_.assign(static_cast<size_t>(kTexW) * 2, 0.0f);
  fill_verts_.assign(static_cast<size_t>(kTexW) * 4, -1.0f);
  peak_verts_.assign(static_cast<size_t>(kTexW) * 2, 0.0f);
  grid_verts_.reserve(24);
  for (int k = 0; k <= 4; ++k) {
    const float x = -1.0f + 0.5f * k;
    grid_verts_.push_back(x);
    grid_verts_.push_back(-1.0f);
    grid_verts_.push_back(x);
    grid_verts_.push_back(1.0f);
  }
}

WaterfallWidget::~WaterfallWidget() {
  // 若 GL 资源仍在，在析构里释放需要先 makeCurrent
  makeCurrent();
  if (tex_) glDeleteTextures(1, &tex_);
  if (lut_tex_) glDeleteTextures(1, &lut_tex_);
  if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
  if (line_vbo_) glDeleteBuffers(1, &line_vbo_);
  doneCurrent();
}

void WaterfallWidget::setDbRange(float floor_db, float ceil_db) {
  db_floor_ = floor_db;
  db_ceil_ = ceil_db;
  update();
}

void WaterfallWidget::setRfCenter(double hz) {
  rf_center_hz_ = hz;
  update();
}

void WaterfallWidget::setColorMap(radio::app::WaterfallMap m) {
  if (m == map_) return;
  map_ = m;
  lut_dirty_ = true;
  update();
}

void WaterfallWidget::pushRow(const uint8_t* row, int cols) {
  if (cols != kTexW) return;  // 显示列数在 M0 固定；M2 缩放时重映射
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  if (last_push_ms_ > 0) {
    const double dt = static_cast<double>(now - last_push_ms_);
    if (dt > 0.0 && dt < 2000.0)
      row_interval_ms_ = row_interval_ms_ > 0.0 ? row_interval_ms_ * 0.8 + dt * 0.2 : dt;
  }
  last_push_ms_ = now;
  std::memcpy(row_.data(), row, static_cast<size_t>(cols));
  row_pending_ = true;
  update();
}

void WaterfallWidget::pushSpectrum(const float* col_db, int cols) {
  if (cols != kTexW) return;
  fft_cols_ = cols;
  std::memcpy(line_db_.data(), col_db, sizeof(float) * static_cast<size_t>(cols));
  line_dirty_ = true;  // 谱线顶点重算与重传推迟到 paintGL（GPU 调度：脏才动）
}

void WaterfallWidget::pushPeak(const float* col_db, int cols) {
  if (cols != kTexW) return;
  std::memcpy(peak_db_.data(), col_db, sizeof(float) * static_cast<size_t>(cols));
}

void WaterfallWidget::mousePressEvent(QMouseEvent* e) {
  // 按下只记录起点：是否框选由移动距离决定，否则释放=点击调频
  if (e->button() != Qt::LeftButton) return;
  pressed_ = true;
  dragging_ = false;
  drag_x0_ = drag_x1_ = static_cast<float>(e->position().x());
}

void WaterfallWidget::mouseMoveEvent(QMouseEvent* e) {
  hover_x_ = static_cast<int>(e->position().x());
  update();  // 光标读数随 hover 刷新
  if (!pressed_) return;
  drag_x1_ = static_cast<float>(e->position().x());
  if (!dragging_ && std::abs(drag_x1_ - drag_x0_) > 6.0f) dragging_ = true;
  if (dragging_) update();  // 橡皮筋重绘
}

void WaterfallWidget::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton || !pressed_) return;
  pressed_ = false;
  if (dragging_) {
    dragging_ = false;
    const float w = static_cast<float>(width());
    const float lo = std::min(drag_x0_, drag_x1_) / w;
    const float hi = std::max(drag_x0_, drag_x1_) / w;
    if (hi - lo > 0.005f) setZoom(lo, hi);  // 太小的框当误触，按点击处理
    else update();
  } else {
    const double frac = std::clamp(e->position().x() / width(), 0.0, 1.0);
    emit freqPicked(frac);
  }
}

void WaterfallWidget::leaveEvent(QEvent*) {
  hover_x_ = -1;
  update();
}

void WaterfallWidget::mouseDoubleClickEvent(QMouseEvent*) {
  setZoom(0.0f, 1.0f);  // 双击复位
}

void WaterfallWidget::wheelEvent(QWheelEvent* e) {
  // 滚轮以光标为中心缩放显示区间（纯显示层，分辨率不随缩放增加）
  const float frac = static_cast<float>(e->position().x()) / width();
  const float span = zoom_hi_ - zoom_lo_;
  const float factor = e->angleDelta().y() > 0 ? 1.25f : 0.8f;
  const float new_span = std::clamp(span / factor, 1.0f / 64.0f, 1.0f);
  const float center = zoom_lo_ + frac * span;
  setZoom(center - frac * new_span, center + (1.0f - frac) * new_span);
}

void WaterfallWidget::setZoom(float lo, float hi) {
  // 跨度下限 1/64 ≈ 16 列，再窄没有信息量。算术交给 spectrum_axis：
  // 之前这里手写「围绕中心外扩」，在 0.99..1.00 这种贴边请求上会把窗推出
  // [0,1]（算出 0.987..1.003），右边刻度直接报 24.07k —— 越过奈奎斯特。
  // 正确做法是平移。见 clampZoomWindow 的注释。
  const auto [clamped_lo, clamped_hi] =
      radio::app::clampZoomWindow(lo, hi, 1.0 / 64.0);
  zoom_lo_ = static_cast<float>(clamped_lo);
  zoom_hi_ = static_cast<float>(clamped_hi);
  line_dirty_ = true;  // 谱线顶点按新区间重映射
  update();
}

bool WaterfallWidget::buildPrograms() {
  auto ok = [](QOpenGLShaderProgram& p, const char* v, const char* f) {
    return p.addShaderFromSourceCode(QOpenGLShader::Vertex, v) &&
           p.addShaderFromSourceCode(QOpenGLShader::Fragment, f) && p.link();
  };
  if (!ok(wf_prog_, kQuadVert, kWaterfallFrag)) return false;
  if (!ok(line_prog_, kLineVert, kLineFrag)) return false;
  return true;
}

void WaterfallWidget::initializeGL() {
  initializeOpenGLFunctions();
  gl_ok_ = buildPrograms();
  if (!gl_ok_) {
    qWarning("waterfall: shader 编译失败，降级为纯色");
    return;
  }

  // R8 环形纹理（GLES2 上下文退回 LUMINANCE：那边没有 R8 纹理/GL_RED）
  const QSurfaceFormat fmt = context() ? context()->format() : QSurfaceFormat();
  const bool es2 = fmt.renderableType() == QSurfaceFormat::OpenGLES &&
                   fmt.majorVersion() < 3;
  tex_internal_ = es2 ? GL_LUMINANCE : GL_R8;
  tex_format_ = es2 ? GL_LUMINANCE : GL_RED;

  glGenTextures(1, &tex_);
  glBindTexture(GL_TEXTURE_2D, tex_);
  glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(tex_internal_), kTexW,
               kTexH, 0, tex_format_, GL_UNSIGNED_BYTE, nullptr);
  // 预填充底色行（噪底亮度）：不填的话刚启动时还没写过的行是全黑的，
  // 要等瀑布把它们从画面上挤出去才正常
  {
    std::vector<uint8_t> pre(static_cast<size_t>(kTexW), 26);
    for (int r = 0; r < kTexH; ++r)
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, r, kTexW, 1, tex_format_,
                      GL_UNSIGNED_BYTE, pre.data());
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  // 手机上纹理被放大显示（1024 列铺满约 2300 物理像素，一列 2.25 px），
  // NEAREST 会把每条频迹画成 2 px 宽的台阶——就是「段落感」。双线性把台阶
  // 摊成斜坡；纵向跨环尾的那一次插值取的是时间上相邻的两行，不会串画面
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  // 色标 LUT（256×1 RGBA，GL_TEXTURE1）：内容由 waterfallMapLut 生成，
  // paintGL 里 lut_dirty_ 时重建；片元着色器按 t 采样它
  glGenTextures(1, &lut_tex_);
  glBindTexture(GL_TEXTURE_2D, lut_tex_);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  {
    std::vector<uint8_t> lut(256 * 4);
    radio::app::waterfallMapLut(map_, lut.data(), 256);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 1, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, lut.data());
    lut_dirty_ = false;
  }

  // 瀑布满幅四边形（两个三角形，顶边 y=0.30 与 paintGL 绘制区带一致——
  // 静态几何一次上传；GPU 调度：paintGL 不再每帧重传 STATIC_DRAW）
  const float quad[] = {-1, -1, 1, -1, 1, 0.30f, -1, -1, 1, 0.30f, -1, 0.30f};
  glGenBuffers(1, &quad_vbo_);
  glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

  // 频率网格：静态，一次上传
  glGenBuffers(1, &grid_vbo_);
  glBindBuffer(GL_ARRAY_BUFFER, grid_vbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * grid_verts_.size(),
               grid_verts_.data(), GL_STATIC_DRAW);

  glGenBuffers(1, &line_vbo_);
  glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);
  glBufferData(GL_ARRAY_BUFFER,
               sizeof(float) * 4 * static_cast<size_t>(kTexW), nullptr,
               GL_DYNAMIC_DRAW);

  glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  // vsync：Qt6 的 QSurfaceFormat 默认 swapInterval=1 且 QOpenGLWidget 合成
  // 已对齐 vsync；Android GLES 上若出现撕裂再按平台显式设置（这里不硬编码，
  // 免得桌面驱动不支持 -1 自适应刷新时反而锁死帧率）
}

void WaterfallWidget::resizeGL(int, int) { /* viewport 由 QOpenGLWidget 维护 */ }

void WaterfallWidget::paintGL() {
  glClear(GL_COLOR_BUFFER_BIT);
  if (!gl_ok_) return;

  if (row_pending_) {
    glBindTexture(GL_TEXTURE_2D, tex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, next_row_, kTexW, 1, tex_format_,
                    GL_UNSIGNED_BYTE, row_.data());
    next_row_ = (next_row_ + 1) % kTexH;
    row_pending_ = false;
  }

  // ---- 瀑布（下 2/3 区带，独立，不与谱线重叠）----
  // 顶边 y=0.30：最新行在瀑布顶部，向下滚动。
  // quad 静态 VBO（initializeGL 一次上传，顶点已含 0.30 边界）
  wf_prog_.bind();
  if (lut_dirty_) {
    std::vector<uint8_t> lut(256 * 4);
    radio::app::waterfallMapLut(map_, lut.data(), 256);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, lut_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 1, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, lut.data());
    lut_dirty_ = false;
  }
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, tex_);
  wf_prog_.setUniformValue("uTex", 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, lut_tex_);
  wf_prog_.setUniformValue("uLut", 1);
  glActiveTexture(GL_TEXTURE0);
  // 瀑布只占纹理高度的 0.65（y=0.30..1.0）：偏移要减去这段，
  // 否则最新一行落在可见区之外，画面固定滞后 ~0.35 屏（约 6 秒 @15fps）。
  wf_prog_.setUniformValue(
      "uRowOff",
      static_cast<float>(next_row_ - 1) / static_cast<float>(kTexH) - 0.65f);
  wf_prog_.setUniformValue("uX0", zoom_lo_);
  wf_prog_.setUniformValue("uX1", zoom_hi_);
  glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
  const int a_pos_wf = wf_prog_.attributeLocation("aPos");
  wf_prog_.enableAttributeArray(a_pos_wf);
  wf_prog_.setAttributeBuffer(a_pos_wf, GL_FLOAT, 0, 2);
  glDrawArrays(GL_TRIANGLES, 0, 6);
  wf_prog_.disableAttributeArray(a_pos_wf);
  wf_prog_.release();

  // ---- 频率网格（静态 VBO：bind+draw，零每帧上传；屏幕等分，与缩放无关）----
  line_prog_.bind();
  line_prog_.setUniformValue("uColor", radio::app::theme::specGrid());
  glBindBuffer(GL_ARRAY_BUFFER, grid_vbo_);
  const int a_pos_grid = line_prog_.attributeLocation("aPos");
  line_prog_.enableAttributeArray(a_pos_grid);
  line_prog_.setAttributeBuffer(a_pos_grid, GL_FLOAT, 0, 2);
  glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(grid_verts_.size() / 2));
  line_prog_.disableAttributeArray(a_pos_grid);
  line_prog_.release();

  // ---- 谱线（上 1/3 区带：基线在 y=0.34，峰值向上到 y=0.96）----
  // GPU 调度：顶点只在谱线数据变脏时重算+重传（line_dirty_）；
  // 1024 次三角函数/帧的 CPU 开销与 24KB/帧的重传全部消掉
  const float span = db_ceil_ - db_floor_;
  if (line_dirty_) {
    const float y0 = 0.34f, y1 = 0.96f;
    // 缩放显示：只重映射 [zoom_lo_, zoom_hi_] 区间内的列到全屏宽
    const int c0 = static_cast<int>(zoom_lo_ * (kTexW - 1));
    const int c1 = static_cast<int>(zoom_hi_ * (kTexW - 1));
    line_count_ = c1 - c0 + 1;
    for (int i = c0; i <= c1; ++i) {
      float norm = (line_db_[static_cast<size_t>(i)] - db_floor_) / span;
      if (norm < 0.0f) norm = 0.0f;
      if (norm > 1.0f) norm = 1.0f;
      const float x = -1.0f + 2.0f *
          ((static_cast<float>(i) / (kTexW - 1)) - zoom_lo_) /
          (zoom_hi_ - zoom_lo_);
      const float y = y0 + (y1 - y0) * norm;
      const size_t j = static_cast<size_t>(i - c0);
      line_verts_[j * 2] = x;
      line_verts_[j * 2 + 1] = y;
      fill_verts_[j * 4] = x;
      fill_verts_[j * 4 + 1] = y0;
      fill_verts_[j * 4 + 2] = x;
      fill_verts_[j * 4 + 3] = y;
      // 峰值保持线顶点同步重映射（琥珀 max-hold，画在谱线上方）
      float pnorm = (peak_db_[static_cast<size_t>(i)] - db_floor_) / span;
      if (pnorm < 0.0f) pnorm = 0.0f;
      if (pnorm > 1.0f) pnorm = 1.0f;
      const float py = y0 + (y1 - y0) * pnorm;
      peak_verts_[j * 2] = x;
      peak_verts_[j * 2 + 1] = py;
    }
    line_dirty_ = false;
  }

  line_prog_.bind();
  glBindBuffer(GL_ARRAY_BUFFER, line_vbo_);

  // 填充（谱线同色低透明度，SDR++ 口径）
  line_prog_.setUniformValue("uColor", radio::app::theme::specFill());
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * fill_verts_.size(),
               fill_verts_.data(), GL_DYNAMIC_DRAW);
  const int a_pos_fill = line_prog_.attributeLocation("aPos");
  line_prog_.enableAttributeArray(a_pos_fill);
  line_prog_.setAttributeBuffer(a_pos_fill, GL_FLOAT, 0, 2);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, line_count_ * 2);
  line_prog_.disableAttributeArray(a_pos_fill);

  // 描边（青色谱线，2px 在多数驱动上生效）
  line_prog_.setUniformValue("uColor", radio::app::theme::specTrace());
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * line_verts_.size(),
               line_verts_.data(), GL_DYNAMIC_DRAW);
  const int a_pos_line = line_prog_.attributeLocation("aPos");
  line_prog_.enableAttributeArray(a_pos_line);
  line_prog_.setAttributeBuffer(a_pos_line, GL_FLOAT, 0, 2);
  glLineWidth(2.0f);
  glDrawArrays(GL_LINE_STRIP, 0, line_count_);

  // 峰值保持线（黄 max-hold）：复用谱线的 attribute 配置，只换 buffer 内容
  line_prog_.setUniformValue("uColor", radio::app::theme::specPeak());
  glBufferData(GL_ARRAY_BUFFER, sizeof(float) * peak_verts_.size(),
               peak_verts_.data(), GL_DYNAMIC_DRAW);
  glDrawArrays(GL_LINE_STRIP, 0, line_count_);
  line_prog_.disableAttributeArray(a_pos_line);
  line_prog_.release();

  // ---- 文字层（QPainter 叠加在 GL 之上）：音频偏移刻度 ----
  // 本仓瀑布是解调音频的单边谱（2048@48k → 0..24 kHz），不是 RF 频谱：
  // 横轴如实标音频偏移；SSB 模式点击谱区（freqPicked）按模式换算 RF 跳频
  QPainter p(this);
  QFont f = p.font();
  f.setPointSize(8);
  p.setFont(f);
  p.setPen(radio::app::theme::specAxis());
  const int w = width();
  // 与 MainWindow 里 analyzer/synth 的 48000.0 同值；奈奎斯特 = 24 kHz。
  // 刻度算式必须走 spectrum_axis，别再在这里手写第二套：写死 *24.0f 的那版
  // 和带单测的那版会各自漂移，而漂移出去的是用户看得见的那一行字。
  
  for (int k = 0; k <= 4; ++k) {
    const int x = static_cast<int>(k / 4.0 * (w - 1));
    QString label;
    if (rf_center_hz_ > 0.0) {
      // IQ 宽带：列 0 = 中心 − fs/2，直接标 RF（MHz，三位小数）
      const double rf = radio::app::columnToRfHz(
          x, w, sample_rate_hz_, zoom_lo_, zoom_hi_, rf_center_hz_);
      label = QString::number(rf / 1e6, 'f', 3);
    } else {
      const double hz = radio::app::columnToAudioHz(
          x, w, sample_rate_hz_, zoom_lo_, zoom_hi_);
      const float khz = static_cast<float>(hz / 1000.0);
      label = khz < 9.95f ? QString::number(khz, 'f', 1) + "k"
                          : QString::number(static_cast<int>(khz + 0.5f)) + "k";
    }
    // 文字盒必须整体落在控件内：原来写 height()-6 而盒高 14，等于有 8px 画到
    // 控件底边之外——真机上看到的就是"横轴数字只剩上半截"。底部刻度带
    // 从 height()-16 起（与下面 wf_bot 的留边一致）。
    p.drawText(std::max(0, x - 14), height() - 16, 44, 14,
               Qt::AlignLeft | Qt::AlignVCenter, label);
  }
  // 右上角两行说明都压在频谱描迹上，先垫一块半透明底再写字（dB 左边那列
  // 早就有底衬，这两行漏了 —— 手机截图上是"数字糊成一团"）。
  p.fillRect(QRect(w - 100, 4, 96, 18), QColor(0, 0, 0, 190));
  p.drawText(w - 96, 6, 90, 14, Qt::AlignRight | Qt::AlignVCenter,
             radio::app::I18n::t(rf_center_hz_ > 0.0 ? "频率 MHz" : "音频偏移 kHz"));

  // ---- P1-b 可读性层（与 OnAir 基线对比后补的六件）----
  // 区带几何与 paintGL 的 NDC 约定同源：谱线 0.34..0.96，瀑布 0.30..-1
  const int spec_top = static_cast<int>((1.0f - 0.96f) * 0.5f * height());
  const int spec_bot = static_cast<int>((1.0f - 0.34f) * 0.5f * height());
  const int wf_top = static_cast<int>((1.0f - 0.30f) * 0.5f * height());
  const int wf_bot = height() - 16;  // 与底部频率刻度留出的边距一致
  const float span_db = db_ceil_ - db_floor_;

  // ① dB 网格 + 标尺（10 dB 一格）
  if (span_db > 1.0f) {
    for (const double tick :
         radio::app::dbTickValues(db_floor_, db_ceil_, 10.0)) {
      const int y = spec_bot - static_cast<int>(
          (tick - db_floor_) / span_db * (spec_bot - spec_top));
      p.setPen(QPen(radio::app::theme::specGrid(), 1.0));
      p.drawLine(0, y, w, y);
      const QRect r(3, y - 7, 58, 14);
      p.fillRect(QRect(r.x() - 2, r.y(), r.width() + 2, r.height()),
                 QColor(0, 0, 0, 90));
      p.setPen(QColor(150, 158, 168, 210));
      p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter,
                 QString::number(static_cast<int>(tick)) + " dB");
    }
  }

  // ② RBW / 每像素分辨率：RBW 用分析器真实点数；未知时只说「列宽」，不冒充 RBW
  if (fft_cols_ > 0 && sample_rate_hz_ > 0.0) {
    const int bins = fft_bins_ > 0 ? fft_bins_ : fft_cols_;
    const double per_bin_khz = sample_rate_hz_ / bins / 1000.0;
    const double kpx = per_bin_khz * bins /
                       (std::max(1, w) * static_cast<double>(zoom_hi_ - zoom_lo_));
    p.fillRect(QRect(w - 344, 20, 340, 18), QColor(0, 0, 0, 190));  // 同上：先垫底
    p.setPen(radio::app::theme::specAxis());
    p.drawText(w - 340, 22, 336, 14, Qt::AlignRight | Qt::AlignVCenter,
               radio::app::I18n::t("%1 %2 kHz/点 · %3 kHz/px")
                   .arg(fft_bins_ > 0 ? QStringLiteral("RBW") : radio::app::I18n::t(QStringLiteral("列宽")))
                   .arg(per_bin_khz, 0, 'f', per_bin_khz < 10.0 ? 2 : 1)
                   .arg(kpx, 0, 'f', kpx < 10.0 ? 2 : 1));
  }

  // ③ 色标（与片元着色器同一条 LUT 口径：app/waterfall_colormap）
  {
    const int cb_x = w - 16;
    const int cb_h = std::max(1, wf_bot - wf_top);
    constexpr int kBands = 64;
    for (int i = 0; i < kBands; ++i) {
      const float t = static_cast<float>(kBands - 1 - i) / (kBands - 1);
      const auto c = radio::app::waterfallMapColor(map_, t);
      p.fillRect(cb_x, wf_top + i * cb_h / kBands, 10,
                 cb_h / kBands + 1, QColor::fromRgbF(c.r, c.g, c.b));
    }
    p.setPen(QColor(200, 206, 214, 220));
    p.drawRect(cb_x, wf_top, 10, cb_h);
    p.setPen(QColor(174, 182, 192, 200));
    p.drawText(cb_x - 44, wf_top - 2, 40, 12,
               Qt::AlignRight | Qt::AlignVCenter,
               QString::number(static_cast<int>(db_ceil_)));
    p.drawText(cb_x - 44, wf_top + cb_h - 10, 40, 12,
               Qt::AlignRight | Qt::AlignVCenter,
               QString::number(static_cast<int>(db_floor_)));
  }

  // ④ 时间轴（行间隔实测 EMA；未收到行时不画，免得编一个数字）
  if (row_interval_ms_ > 1.0 && wf_bot > wf_top + 8) {
    const double total_s = kTexH * row_interval_ms_ / 1000.0;
    p.setPen(QColor(174, 182, 192, 150));
    for (int k = 1; k <= 4; ++k) {
      const int y = wf_top + (wf_bot - wf_top) * k / 4;
      const double secs = total_s * k / 4.0;
      p.drawText(3, y - 6, 42, 12, Qt::AlignLeft | Qt::AlignVCenter,
                 QString::number(secs, 'f', secs < 10.0 ? 1 : 0) + "s");
    }
  }

  // ⑤ 光标读数（竖直准线 + 频率 + 该列 dB）
  if (hover_x_ >= 0 && hover_x_ < w) {
    p.setPen(QPen(QColor(255, 255, 255, 60), 1.0));
    p.drawLine(hover_x_, 0, hover_x_, height());
    const int col = std::clamp(
        static_cast<int>(static_cast<double>(hover_x_) / (w - 1) * (kTexW - 1)),
        0, kTexW - 1);
    const QRect r(6, spec_top + 2, 210, 16);
    p.fillRect(QRect(r.x() - 2, r.y() - 1, r.width() + 2, r.height() + 2),
               QColor(0, 0, 0, 120));
    p.setPen(QColor(255, 213, 79, 230));
    if (rf_center_hz_ > 0.0) {
      const double rf = radio::app::columnToRfHz(
          hover_x_, w, sample_rate_hz_, zoom_lo_, zoom_hi_, rf_center_hz_);
      p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter,
                 QString("★ %1 MHz · %2 dB")
                     .arg(rf / 1e6, 0, 'f', 4)
                     .arg(line_db_[static_cast<size_t>(col)], 0, 'f', 1));
    } else {
      const double hz = radio::app::columnToAudioHz(
          hover_x_, w, sample_rate_hz_, zoom_lo_, zoom_hi_);
      p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter,
                 QString("★ %1 kHz · %2 dB")
                     .arg(hz / 1000.0, 0, 'f', 2)
                     .arg(line_db_[static_cast<size_t>(col)], 0, 'f', 1));
    }
  }
  // 框选橡皮筋：两根竖线 + 中间淡琥珀填充
  if (pressed_ && dragging_) {
    const int x0 = static_cast<int>(drag_x0_), x1 = static_cast<int>(drag_x1_);
    p.setPen(QColor(255, 179, 0, 220));
    p.drawLine(x0, 0, x0, height());
    p.drawLine(x1, 0, x1, height());
    p.fillRect(std::min(x0, x1), 0, std::abs(x1 - x0), height(),
               QColor(255, 179, 0, 30));
  }
}

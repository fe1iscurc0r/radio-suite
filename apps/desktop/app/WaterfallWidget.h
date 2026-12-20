// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/WaterfallWidget.h — QOpenGLWidget 瀑布 + 频谱线
//
// M0：纹理滚屏（R8 行环 + GLSL colormap）+ GL_LINE_STRIP 谱线。
// M2：滚轮缩放/拖拽框选/双击复位、dsp 线程供给（ring buffer 双缓冲）。
#pragma once

#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <cstdint>
#include <vector>

#include "app/waterfall_colormap.h"

class QMouseEvent;
class QWheelEvent;
class QPainter;

class WaterfallWidget : public QOpenGLWidget, protected QOpenGLFunctions {
  Q_OBJECT
 public:
  static constexpr int kTexW = 1024;  // 显示列数
  // 环形行数：512 行 @30fps = 17 s 存量，画面上可见的是其中 0.65（≈11 s）。
  // 行数跟着帧率一起翻倍，否则提帧率会把历史时长砍半（原来 256 行 @15fps
  // 同样是 17 s 存量 / 11 s 可见）
  static constexpr int kTexH = 512;

  explicit WaterfallWidget(QWidget* parent = nullptr);
  ~WaterfallWidget() override;

  // 显示映射（dB → 纹理亮度 / 谱线高度）
  float dbFloor() const { return db_floor_; }
  float dbCeil() const { return db_ceil_; }
  void setDbRange(float floor_db, float ceil_db);
  // 采样率只用在两处读数：RBW 与频率刻度；默认 48 kHz（与 MainWindow 同一口径）
  void setSampleRate(double hz) { sample_rate_hz_ = hz; }
  // 分析器 FFT 点数（RBW = fs/bins）；0 = 未知，退回按显示列数标注「列宽」
  void setFftSize(int bins) { fft_bins_ = bins; }
  // IQ 宽带显示（WO-276 P2-b）：中心频率 > 0 时横轴与光标改标 RF（MHz）；
  // 0 = 保持解调音频口径（0..fs/2 音频偏移 kHz）
  void setRfCenter(double hz);
  double rfCenter() const { return rf_center_hz_; }
  // 瀑布色标（WO-276 P1-c）：LUT 纹理与色标条共用 waterfall_colormap 的唯一口径
  void setColorMap(radio::app::WaterfallMap m);
  radio::app::WaterfallMap colorMap() const { return map_; }
  float zoomLo() const { return zoom_lo_; }
  float zoomHi() const { return zoom_hi_; }

 public slots:
  // 传入一列已按显示列数降采样的数据；内部只存副本，GL 上传在 paintGL 统一做
  void pushRow(const uint8_t* row, int cols);
  void pushSpectrum(const float* col_db, int cols);
  // 峰值保持线（琥珀）：与谱线同列数；未开启峰值保持时 MainWindow 不推
  void pushPeak(const float* col_db, int cols);

 signals:
  // 用户点击谱区 → 该列的归一化音频偏移（0..1 = 0..24 kHz）。
  // SSB 模式下 MainWindow 换算成 RF 跳频；AM/FM 解调音频与 RF 无简单映射，不跳
  void freqPicked(double frac);

 protected:
  void initializeGL() override;
  void resizeGL(int w, int h) override;
  void paintGL() override;
  void mousePressEvent(QMouseEvent*) override;
  // M2 交互兑现：滚轮以光标为中心缩放、左键框选放大、双击复位；
  // 按下后没挪动过的释放按「点击调频」处理（freqPicked）
  void wheelEvent(QWheelEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void mouseReleaseEvent(QMouseEvent*) override;
  void mouseDoubleClickEvent(QMouseEvent*) override;
  void leaveEvent(QEvent*) override;

 private:
  bool buildPrograms();
  // 可读性层（P1-b）：dB 网格/标尺、RBW、色标、时间轴、频率刻度、光标读数。
  // 全部用 QPainter 画在 GL 之上，数据只取本类已有事实，不引入新依赖。
  void drawOverlay(QPainter& p);
  // 显示缩放（归一化列区间 ⊂ [0,1]）：纯显示层，从 1024 列全谱取子区间拉伸，
  // 分辨率不增加；谱线/填充/网格/刻度全部跟随该区间
  void setZoom(float lo, float hi);
  float zoom_lo_ = 0.0f;
  float zoom_hi_ = 1.0f;
  bool dragging_ = false;   // 框选中（按下后挪过 6px 才算，否则释放=点击调频）
  bool pressed_ = false;
  float drag_x0_ = 0.0f;
  float drag_x1_ = 0.0f;
  int line_count_ = kTexW;  // 谱线/填充绘制的实际顶点数（缩放后 < kTexW）

  // R8 单通道纹理：桌面 GL / GLES3 用 GL_R8+GL_RED；GLES2 上下文没有这两个
  // 常量，退回 GL_LUMINANCE（ES2 下取样 .r 仍是亮度值）
  unsigned tex_ = 0;
  unsigned tex_internal_ = 0;  // GL_R8 或 GL_LUMINANCE
  unsigned tex_format_ = 0;    // GL_RED 或 GL_LUMINANCE
  int next_row_ = 0;  // 下一个写入行 = 当前最旧行（也是显示底边）
  bool row_pending_ = false;
  bool line_dirty_ = true;  // 谱线顶点脏标志（GPU 调度：脏才重算+重传）
  std::vector<uint8_t> row_;
  std::vector<float> line_db_;
  std::vector<float> peak_db_;
  std::vector<float> line_verts_;    // 谱线描边（2N）
  std::vector<float> fill_verts_;    // 谱线下方填充（triangle strip：每列 2 顶点 = 4N float）
  std::vector<float> peak_verts_;    // 峰值保持线顶点（2N）
  std::vector<float> grid_verts_;    // 频率网格竖线（GL_LINES）
  bool gl_ok_ = true;

  QOpenGLShaderProgram wf_prog_;
  QOpenGLShaderProgram line_prog_;
  unsigned quad_vbo_ = 0;
  unsigned grid_vbo_ = 0;   // 静态网格（initializeGL 一次上传，paintGL 只 bind+draw）
  unsigned line_vbo_ = 0;

  float db_floor_ = -115.0f;
  float db_ceil_ = -15.0f;

  double sample_rate_hz_ = 48000.0;
  int fft_cols_ = 0;               // pushSpectrum 的 cols（显示列数）
  int fft_bins_ = 0;               // 分析器真实 FFT 点数（RBW 用它）
  double row_interval_ms_ = 0.0;   // pushRow 间隔 EMA（时间轴用实测，不猜帧率）
  qint64 last_push_ms_ = 0;
  int hover_x_ = -1;               // 光标列（像素），-1 = 不在控件上
  double rf_center_hz_ = 0.0;      // >0 = IQ 宽带口径（横轴/光标标 RF）
  radio::app::WaterfallMap map_ = radio::app::WaterfallMap::Classic;
  unsigned lut_tex_ = 0;           // 256×1 RGBA 色标 LUT（GL_TEXTURE1）
  bool lut_dirty_ = true;
};

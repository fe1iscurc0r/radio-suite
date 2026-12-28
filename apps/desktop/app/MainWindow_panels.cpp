#include "app/MainWindow.h"
#include "ui_common/theme.h"
// SPDX-License-Identifier: AGPL-3.0-or-later
// radio-suite · app/MainWindow_panels.cpp — MainWindow 桌面 UI 构建域（同一类的第二实现文件）：
// 连接对话框 / 桌面一屏两列布局 / APRS·WSJT-X·FT8 面板对象与接线 / LCD 频率带 / 大按键列 / HamLog 融合区。

#include "app/aprs_panel.h"
#include "app/connect_dialog.h"
#include "app/cw_keyer.h"
#include "app/dtmf_dialog.h"
#include "app/ft8_panel.h"
#include "app/i18n.h"
#include "app/icons.h"
#include "app/kanban_panel.h"
#include "app/memory_channel.h"
#include "app/meter_widgets.h"
#include "app/mode_buttons.h"
#include "app/network_audio.h"
#include "app/self_check_dialog.h"
#include "app/set_mode_dialog.h"
#include "app/sidecar_dialog.h"
#include "app/signal_workbench.h"
#include "app/sstv_dialog.h"
#include "app/satellite_panel.h"
#include "app/satellite_tracker.h"
#include "app/scanner_workbench.h"
#include "app/touch_dialog.h"
#ifdef RADIO_SUITE_HAVE_CLUSTER
#include "app/cluster_panel.h"
#endif
#include "app/voice_memory.h"
#include "app/wsjtx_panel.h"
#include "aprs/aprs.h"
#include "audio/audio_in.h"
#include "audio/audio_out.h"
#include "modes/mode_registry.h"
#include "ui_common/app_settings.h"

#include <QDialog>
#include <QFont>
#include <QFrame>
#include <QGroupBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStringList>
#include <QVBoxLayout>
#include <QWidget>

#ifdef Q_OS_ANDROID
#include <QGuiApplication>
#include <QScreen>
#endif

#include <string>
#include <utility>
#include <cstdio>

#ifdef RADIO_SUITE_HAVE_LOGBOOK
#include "app/wsjtx_client.h"
#include "app/wsjtx_logbook.h"
#include "logbook/hamlog_workbench.h"
#endif

void MainWindow::openConnectDialog() {
  ConnectDialog dlg(radio::app::loadLinkPrefs(), this);
  if (dlg.exec() != QDialog::Accepted) return;
  radio::app::saveLinkPrefs(dlg.prefs());
  // 本次会话的 transport 已经建好，不能假装切了链路：文案只说已保存
  flashStatus(
      QString("链路设置已保存（%1），重启 radio-suite 生效")
          .arg(radio::app::linkName(dlg.prefs().link)),
      false);
}

// 桌面：一屏两列（C1/C2 量过，手机宽度放不下这套，手机上走 buildAndroidUi）
void MainWindow::buildDesktopUi() {
  auto* central = new QWidget(this);
  auto* root = new QVBoxLayout(central);

  // ---- 顶栏（主）：LCD 风频率带（原厂琥珀屏）+ PTT + 连接 ----
  auto* top = new QHBoxLayout();
  top->addWidget(buildLcdBand(central, false), 1);

  ptt_btn_ = new QPushButton("PTT", central);
  ptt_btn_->setMinimumHeight(84);
  ptt_btn_->setMinimumWidth(220);
  QFont bold = ptt_btn_->font();
  bold.setBold(true);
  bold.setPointSize(15);
  ptt_btn_->setFont(bold);
  connect(ptt_btn_, &QPushButton::clicked, this,
          [this] { session_.pttButtonPressed(); });
  top->addWidget(ptt_btn_);

  // 连接设置（原厂 Connect Setting 件）：保存写持久化偏好，重启后由 launch_config 建链路
  auto* conn_btn = new QPushButton("连接…", central);
  conn_btn->setMinimumSize(88, 40);
  connect(conn_btn, &QPushButton::clicked, this, &MainWindow::openConnectDialog);
  top->addWidget(conn_btn);

  // R9：语言开关。按钮文本永远是「对方语言名」（EN / 中文），不在字典里，
  // 所以控件树重译对它是无操作——自己监听 languageChanged 刷新即可。
  auto* lang_btn = new QPushButton(central);
  lang_btn->setMinimumSize(64, 40);
  lang_btn->setToolTip(QStringLiteral("语言 / Language"));
  auto sync_lang_btn = [lang_btn] {
    lang_btn->setText(radio::app::I18n::instance().lang() == radio::app::I18n::En
                          ? QStringLiteral("中文")
                          : QStringLiteral("EN"));
  };
  sync_lang_btn();
  connect(lang_btn, &QPushButton::clicked, this,
          [] { radio::app::I18n::instance().toggle(); });
  connect(&radio::app::I18n::instance(), &radio::app::I18n::languageChanged, this,
          [sync_lang_btn](radio::app::I18n::Lang) { sync_lang_btn(); });
  top->addWidget(lang_btn);

  root->addLayout(top, 0);

  // ---- 主体三区（SDR++ 口径）：左=模块列｜中=仪表+瀑布+频段｜右=检查器 ----
  auto* body = new QHBoxLayout();
  body->setSpacing(8);

  // 左：模块列。原来这 15 个入口是右列 130x64 的彩色大按键，图标挂上去会把
  // "信号工作台"折成三行（桌面截图实测）；改成 190px 单列行（图标 + 名称）后
  // 图标有地方放，扫读也比在一片色块里找更快。
  auto* rail = new QWidget(central);
  rail->setObjectName("moduleRail");
  auto* rail_lay = new QVBoxLayout(rail);
  rail_lay->setContentsMargins(0, 0, 0, 0);
  rail_lay->setSpacing(6);
  auto* rail_title = new QLabel("模块", rail);
  rail_title->setStyleSheet(radio::app::theme::qssTextColor(radio::app::theme::faint()));
  rail_lay->addWidget(rail_title);
  {
    // 顺序必须与 buildBigButtons() 的返回顺序一致
    static const char* kModuleIcons[] = {"aprs",   "scan",   "signal", "satellite",
                                         "wsjtx",  "ft8",    "kanban", "sstv",
                                         "dtmf",   "voice",  "cw",     "settings",
                                         "memory", "selfcheck", "engine"};
    const auto big = buildBigButtons(central);
    for (size_t i = 0; i < big.size(); ++i) {
      auto* b = big[i];
      if (!b) continue;
      b->setMaximumWidth(190);
      b->setMinimumHeight(52);
      QFont bf = b->font();
      bf.setPointSize(11);
      b->setFont(bf);
      if (i < sizeof(kModuleIcons) / sizeof(kModuleIcons[0])) {
        b->setIcon(radio::app::icons::icon(kModuleIcons[i],
                                           radio::app::theme::text(), 18));
        b->setIconSize(QSize(18, 18));
      }
      rail_lay->addWidget(b);
    }
  }
  rail_lay->addStretch(1);
  auto* rail_scroll = new QScrollArea(central);
  rail_scroll->setWidgetResizable(true);
  rail_scroll->setFrameShape(QFrame::NoFrame);
  rail_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  rail_scroll->setWidget(rail);
  rail_scroll->setFixedWidth(170);
  body->addWidget(rail_scroll);

  // 中：仪表条（S 表 + Po/SWR），瀑布随后成为主角
  auto* center = new QVBoxLayout();
  center->setSpacing(8);
  auto* meters_row = new QHBoxLayout();
  meters_row->setSpacing(10);
  createMeters(central);
  meters_row->addWidget(smeter_, 0, Qt::AlignVCenter);
  meters_row->addStretch(1);
  meters_row->addWidget(poswr_, 0, Qt::AlignVCenter);
  center->addLayout(meters_row);

  waterfall_ = new WaterfallWidget(central);
  waterfall_->setSampleRate(48000.0);
  waterfall_->setFftSize(static_cast<int>(kFftSize));
  waterfall_->setDbRange(-110.0f, -10.0f);
  {
    // 色标：设置键 ui/waterfall_map（classic/turbo/viridis/inferno/grey/sdrpp/navy/amber/paper）
    // 未设置时默认 navy（SDR++ Classic 15 段）：底噪落深色端，弱信号不会糊成一片蓝
    const QByteArray map_name =
        radio::ui::appSettings().value("ui/waterfall_map").toString().toUtf8();
    waterfall_->setColorMap(radio::app::waterfallMapFromName(
        map_name.isEmpty() ? "navy" : map_name.constData()));
  }
  waterfall_->setMinimumHeight(260);
  waterfall_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  center->addWidget(waterfall_, 1);
  {
    // 频段快捷条贴频谱下缘（GQRX 书签条口径）。原来 13 个按钮横排，最小宽度
    // 约 780px，会把右侧检查器挤出窗口（实测"直接输入 / AM / WFM"被裁）；
    // 这里取出行内控件按 7 列换行，最小宽度降到约 420px。
    auto* bands_box = new QWidget(central);
    auto* bands_grid = new QGridLayout(bands_box);
    bands_grid->setContentsMargins(0, 0, 0, 0);
    bands_grid->setSpacing(6);
    auto* bands_row = buildBandsRow(central);
    int bc = 0;
    while (auto* it = bands_row->takeAt(0)) {
      if (auto* w = it->widget()) {
        bands_grid->addWidget(w, bc / 7, bc % 7);
        ++bc;
      }
      delete it;
    }
    delete bands_row;
    center->addWidget(bands_box);
  }
  body->addLayout(center, 1);

#ifdef RADIO_SUITE_HAVE_LOGBOOK
  // QSO 列表与 HamLog 工作台按钮已挪进右侧检查器的「QSO」组：
  // 原来它们在中间列被压到 84px 高，最后一行总被切一半（最小窗口截图实测），
  // 而检查器 QSO 组下面正好空着一大片——空间放错地方了。
#endif

  // 右：检查器。原来这些控件行横贯主列，把频谱压成一条；按 SDR++ 的做法收进
  // 右侧分组面板，主列只留"仪表 + 瀑布 + 频段"。
  auto* insp = new QWidget(central);
  auto* insp_lay = new QVBoxLayout(insp);
  insp_lay->setContentsMargins(0, 0, 0, 0);
  insp_lay->setSpacing(10);
  auto add_group = [insp, insp_lay](const char* title) {
    auto* g = new QGroupBox(title, insp);
    auto* v = new QVBoxLayout(g);
    v->setContentsMargins(10, 6, 10, 10);
    v->setSpacing(8);
    insp_lay->addWidget(g);
    return g;
  };
  {
    auto* g = add_group("调谐");
    auto* v = static_cast<QVBoxLayout*>(g->layout());
    v->addWidget(buildDeckWidget(g, /*stacked=*/false));
    v->addLayout(buildVfoRow(g));
  }
  {
    // 这些"行"构造器是按主列全宽设计的，直接塞进检查器会被裁（实测 WFM、
    // NOTCH、"直接输入"都出屏）。这里把行里的控件取出来按列数换行摆成网格。
    auto* g = new QGroupBox("制式与开关", insp);
    auto* grid = new QGridLayout(g);
    grid->setContentsMargins(10, 6, 10, 10);
    grid->setSpacing(6);
    insp_lay->addWidget(g);
    int r = 0;
    auto flow = [&grid, &r](QHBoxLayout* row, int cols) {
      int c = 0;
      while (auto* it = row->takeAt(0)) {
        if (auto* w = it->widget()) {
          grid->addWidget(w, r + c / cols, c % cols);
          ++c;
        }
        delete it;
      }
      delete row;  // 行布局本身是构造器 new 出来的，取空后要释放
      r += (c + cols - 1) / cols;
    };
    flow(buildModeRow(g), 3);
    flow(buildTogglesRow(g), 4);
    flow(buildRitRow(g), 3);
    flow(buildMemRow(g), 3);
    flow(buildAudioRow(g), 2);
  }
#ifdef RADIO_SUITE_HAVE_LOGBOOK
    if (hamlog_.available()) {
      auto* g = add_group("QSO");
      auto* v = static_cast<QVBoxLayout*>(g->layout());
      createQsoWidgets(g, [v](QWidget* w) { v->addWidget(w); });
      // 工作台按钮放在列表之前：检查器高度不够时被挤到折叠线下的是列表（可滚动看），
      // 而不是按钮（原来列表 min 140 + 按钮在最后，整组被挤出可视区、连 QSO 标题都切一半）
      auto* wb_btn = new QPushButton("HamLog 工作台…", g);
      wb_btn->setToolTip("C++ 重构的全表浏览/搜索/统计/ADIF 窗口（同一 Log.db）");
      connect(wb_btn, &QPushButton::clicked, this, [this] {
        auto* wb = new radio::logbook::HamLogWorkbench(this);
        // 带 parent 的 QWidget 默认是子控件：不加 Qt::Window 会内嵌在主窗口左上角
        // 盖住频谱/PTT，且没有标题栏、无法移动。
        wb->setWindowFlag(Qt::Window);
        wb->setWindowTitle("HamLog 工作台 — radio-suite");
        wb->setAttribute(Qt::WA_DeleteOnClose);
        wb->resize(860, 520);
        wb->show();
      });
      v->addWidget(wb_btn);
      // 最近 QSO 列表放最后、给拉伸并压到 90px 下限：吃掉剩余高度的同时，
      // 高度不够时它自己滚动（原 140 会把整组顶出可视区）
      qso_list_ = new QListWidget(g);
      qso_list_->setMinimumHeight(90);
      qso_list_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
      v->addWidget(qso_list_, 1);
      refreshQsoList();
      wireHamlogPanels();
    }
  #endif
  insp_lay->addStretch(1);
  auto* insp_scroll = new QScrollArea(central);
  insp_scroll->setWidgetResizable(true);
  insp_scroll->setFrameShape(QFrame::NoFrame);
  insp_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  insp_scroll->setWidget(insp);
  // 600：检查器内容（调谐组含 deck + VFO 行）的 minimumSizeHint 实测 583px，
  // 而水平滚动是刻意关掉的（避免手指/鼠标横向漂移），面板必须比内容宽，
  // 否则整列按钮被裁——这个宽度是量出来的，不是猜的。
  insp_scroll->setFixedWidth(600);
  body->addWidget(insp_scroll);
  root->addLayout(body, 1);

  status_label_ = new QLabel(radio::app::linkStatusText(link_), central);
  auto* status_row = new QHBoxLayout();
  status_row->addWidget(status_label_);
  auto* signal_button_ = new QPushButton("信号工作台", central);
  signal_button_->setToolTip("BPSK/QPSK 合成信号：质量分、频偏、EVM、星座图");
  connect(signal_button_, &QPushButton::clicked, this, [this] {
    radio::app::SignalWorkbench dlg(this);
    dlg.exec();
  });
  status_row->addWidget(signal_button_);
  auto* scanner_button_ = new QPushButton("扫描器", central);
  scanner_button_->setToolTip("IQ 文件预设信道扫描：功率/SNR/峰值偏移");
  connect(scanner_button_, &QPushButton::clicked, this, [this] {
    // 把主窗 APRS 地图传给扫描器：带位置的预设信道可在地图上标注（WO-276 P5）
    radio::app::ScannerWorkbench dlg(
        this, aprs_panel_ ? aprs_panel_->mapWidget() : nullptr);
    dlg.exec();
  });
  status_row->addWidget(scanner_button_);
  auto* sidecar_button_ = new QPushButton("引擎", central);
  sidecar_button_->setObjectName("sidecarButton");
  sidecar_button_->setToolTip(
      "rigplane sidecar 起停与健康探测（关闭本面板即回收它拉起的进程）");
  connect(sidecar_button_, &QPushButton::clicked, this, [this] {
    radio::app::SidecarDialog dlg(this);
    dlg.exec();
  });
  status_row->addWidget(sidecar_button_);
  status_row->addStretch(1);
  root->addLayout(status_row);

  setCentralWidget(central);
  // 三区最小宽度实测约 1260（模块列 170 + 中列 ≥470 + 检查器 600 + 间距），
  // 窗口最小值必须容得下它，否则 Qt 按最小宽度排版、右侧整片被裁
  setMinimumSize(1300, 860);
  setWindowTitle("radio-suite — IC-705 控制台");
  // 布局诊断：设 RADIO_SUITE_LAYOUT_DEBUG=1 时把各层最小宽度打到 stderr。
  // 用运行时开关而不是编译宏——排查"右侧被裁"这类问题不该要求重配构建目录。
  if (qEnvironmentVariableIsSet("RADIO_SUITE_LAYOUT_DEBUG")) {
    const QSize m = central->layout()->minimumSize();
    fprintf(stderr, "[layout] central min = %dx%d\n", m.width(), m.height());
#ifdef RADIO_SUITE_HAVE_LOGBOOK
    if (qso_list_) {
      fprintf(stderr, "  qso_list_: geom=%dx%d visible=%d hint=%dx%d\n",
              qso_list_->width(), qso_list_->height(), qso_list_->isVisible() ? 1 : 0,
              qso_list_->sizeHint().width(), qso_list_->sizeHint().height());
    } else {
      fprintf(stderr, "  qso_list_: <null>\n");
    }
#endif
    for (auto* child : central->findChildren<QWidget*>()) {
      if (child->isWindow() || !child->parentWidget()) continue;
      const QSize cm = child->minimumSizeHint();
      if (cm.width() > 260)
        fprintf(stderr, "  wide: %s (%s) minHint=%dx%d geom=%dx%d\n",
                child->metaObject()->className(),
                child->objectName().toUtf8().constData(), cm.width(), cm.height(),
                child->width(), child->height());
    }
    fflush(stderr);
  }
}

void MainWindow::createPanels() {
  // APRS 面板先建（hamlog 块要用它 setLoginCall）
  // 独立窗口：地图 + 台站表 + 消息需要横向空间，右列放不下
  aprs_panel_ = new radio::app::AprsPanel(nullptr);
  aprs_panel_->setWindowFlag(Qt::Window);
  aprs_panel_->setWindowTitle("APRS 工作台 — radio-suite");
  aprs_panel_->resize(1080, 720);
  aprs_panel_->hide();
  connect(aprs_panel_, &radio::app::AprsPanel::statusMessage, this,
          [this](const QString& m) { flashStatus(m, false); });

  // WSJT-X 工作台：解码/QSO/WSPR 表 + Reply/Halt/FreeText 控制，独立窗口
  wsjtx_panel_ = new radio::app::WsjtxPanel(nullptr);
  wsjtx_panel_->setWindowFlag(Qt::Window);
  wsjtx_panel_->setWindowTitle("WSJT-X 接入 — radio-suite");
  wsjtx_panel_->resize(1000, 640);
  wsjtx_panel_->hide();
  connect(wsjtx_panel_, &radio::app::WsjtxPanel::statusMessage, this,
          [this](const QString& m, bool err) { flashStatus(m, err); });
  connect(wsjtx_panel_, &radio::app::WsjtxPanel::decodeActivated, this,
          [this](const QString& call, const QString& grid, quint64 hz,
                 const QString& mode) {
            if (qso_call_edit_) qso_call_edit_->setText(call);
            QString text = QString(radio::app::I18n::t("WSJT-X 解码：%1")).arg(call);
            if (hz != 0)
              text += QString(" · %1 MHz").arg(hz / 1e6, 0, 'f', 6);
            if (!mode.isEmpty()) text += " · " + mode;
            if (!grid.isEmpty()) text += " · " + grid;
            flashStatus(text, false);
          });

  // FT8 本机解码台：同一份 RX PCM 自己解，不依赖 WSJT-X 进程
  ft8_panel_ = new radio::app::Ft8Panel(nullptr);
  ft8_panel_->setWindowFlag(Qt::Window);
  ft8_panel_->setWindowTitle("FT8 本机解码 — radio-suite");
  ft8_panel_->resize(900, 560);
  ft8_panel_->hide();

  // 看板：PSDR 进度 + 备忘录（数据真源课表 :8787，服务没起显示降级提示）
  kanban_panel_ = new radio::app::KanbanPanel(nullptr);
  kanban_panel_->setWindowFlag(Qt::Window);
  kanban_panel_->setWindowTitle("看板 — radio-suite");
  kanban_panel_->resize(460, 720);
  kanban_panel_->hide();
  connect(kanban_panel_, &radio::app::KanbanPanel::statusMessage, this,
          [this](const QString& m, bool err) { flashStatus(m, err); });

#ifdef RADIO_SUITE_HAVE_CLUSTER
  cluster_panel_ = new radio::app::ClusterPanel(nullptr);
  cluster_panel_->setWindowFlag(Qt::Window);
  cluster_panel_->setWindowTitle("集群点报 — radio-suite");
  cluster_panel_->resize(860, 640);
  cluster_panel_->hide();
  connect(cluster_panel_, &radio::app::ClusterPanel::statusMessage, this,
          [this](const QString& m, bool err) { flashStatus(m, err); });
  connect(cluster_panel_, &radio::app::ClusterPanel::spotActivated, this,
          [this](quint64 hz, const QString& call, const QString& mode) {
            QString text = QString(radio::app::I18n::t("点报调谐 %1")).arg(call);
            if (session_.tuneTo(hz))
              text += QStringLiteral(" · %1 MHz").arg(hz / 1e6, 0, 'f', 4);
            if (!mode.isEmpty()) text += QStringLiteral(" · %1").arg(mode);
            flashStatus(text, false);
          });
#endif

  // 手机没有系统窗口标题栏/关闭按钮：面板各插一条「标题 + 关闭 ✕」，
  // 尺寸铺满可用屏幕；隐藏（关闭或系统返回键）时把大按键复位，
  // 否则再点一下只是把"看不见的已开窗"关掉，表现为切不过去
  const std::pair<QWidget*, const char*> kPanelTitles[] = {
      {aprs_panel_, "APRS 工作台"},
      {wsjtx_panel_, "WSJT-X 接入"},
      {ft8_panel_, "FT8 本机解码"},
      {kanban_panel_, "看板"},
#ifdef RADIO_SUITE_HAVE_CLUSTER
      {cluster_panel_, "集群点报"},
#endif
  };
  for (const auto& [panel, title] : kPanelTitles) {
    radio::app::touch::addCloseBar(panel, title);
#ifdef Q_OS_ANDROID
    if (const QScreen* screen = QGuiApplication::primaryScreen())
      panel->resize(screen->availableGeometry().size());
#endif
    panel->installEventFilter(this);
  }
  connect(ft8_panel_, &radio::app::Ft8Panel::statusMessage, this,
          [this](const QString& m, bool err) { flashStatus(m, err); });
  connect(ft8_panel_, &radio::app::Ft8Panel::decodeActivated, this,
          [this](const QString& call, const QString& grid, quint64 hz,
                 const QString&) {
            if (qso_call_edit_) qso_call_edit_->setText(call);
            QString text = QString(radio::app::I18n::t("FT8 解码：%1")).arg(call);
            if (hz != 0)
              text += QString(" · %1 MHz").arg(hz / 1e6, 0, 'f', 6);
            if (!grid.isEmpty()) text += " · " + grid;
            flashStatus(text, false);
          });

  // FT8 发射出口：整槽 PCM 走本机声卡直出（与 SSTV 一键发射同一路），
  // PTT 由门禁键控、播完回 RX。不注进 50003 上行：桥队列 200ms 满则丢最旧，
  // 实时语音丢一帧无所谓，15 s 整槽丢不得。
  ft8_panel_->setTxController([this](std::vector<int16_t> pcm, uint32_t rate) {
    if (!ft8_tx_audio_) ft8_tx_audio_ = std::make_unique<radio::audio::AudioOut>();
    // 优先用「音频设置」里选的那块卡（-1 = 系统默认）
    int dev = network_audio_ ? network_audio_->outputDevice() : -1;
    if (dev < 0) dev = ft8_tx_audio_->defaultOutputDevice();
    if (dev < 0) return false;
    // 整槽发射必须独占：已经在 Tx（SSTV/语音正在播）时再叠一路，两路声卡流会
    // 一起进电台，解出来全是垃圾。beginScriptedTx 对已键控状态是放行的，所以自己拦。
    if (session_.gate().phase() == radio::core::PttPhase::Tx) return false;
    if (!session_.beginScriptedTx()) return false;
    const bool started = ft8_tx_audio_->playAsync(
        std::move(pcm), rate, static_cast<uint32_t>(dev),
        [this](bool ok, std::string err) {
          QMetaObject::invokeMethod(
              this,
              [this, ok, err] {
                session_.endScriptedTx();
                flashStatus(ok ? "FT8 整槽播完，已回 RX"
                               : QString("FT8 发射中断：%1").arg(err.c_str()),
                            !ok);
              },
              Qt::QueuedConnection);
        });
    if (!started) {
      session_.endScriptedTx();
      return false;
    }
    return true;
  });

  // FT8 音源「本机麦克风」：采集帧直灌面板，不接电台也能听空口
  // （把喇叭对着麦克风就能自解自己播的槽）。输入设备沿用「音频设置」的
  // audio/in_dev；网络音频在跑时它的 mic_ 已经占着输入设备，这里必须让路。
  ft8_panel_->setCaptureController(
      [this] {
        if (network_audio_ && network_audio_->active()) {
          flashStatus("FT8 麦克风音源让位：网络音频正占着麦克风上行，"
                      "先关网络音频或改回 50003 音源",
                      true);
          return false;
        }
        if (!ft8_capture_)
          ft8_capture_ = std::make_unique<radio::audio::AudioIn>();
        auto st = radio::ui::appSettings();
        int dev = st.value("audio/in_dev", -1).toInt();
        if (dev < 0) dev = ft8_capture_->defaultInputDevice();
        if (dev < 0) {
          flashStatus("FT8 麦克风音源：没有可用输入设备", true);
          return false;
        }
        std::string err;
        const bool ok = ft8_capture_->start(
            static_cast<uint32_t>(dev),
            [this](std::span<const int16_t> frame) {
              if (ft8_panel_) ft8_panel_->feedCapturePcm(frame);
            },
            &err);
        if (!ok) {
          flashStatus(QString("FT8 麦克风采集失败：%1").arg(err.c_str()), true);
          return false;
        }
        flashStatus("FT8 音源切到麦克风（48 kHz s16 mono 采集）", false);
        return true;
      },
      [this] {
        if (ft8_capture_) ft8_capture_->stop();
      });

  // 音源选择记住（-1/未设 = 50003 下行）：麦克风监听是「整晚挂着听」的用法
  {
    auto st = radio::ui::appSettings();
    ft8_panel_->setSource(
        st.value("ft8/source", 0).toInt() == 1
            ? radio::app::Ft8Panel::Source::Microphone
            : radio::app::Ft8Panel::Source::Network);
  }
  connect(ft8_panel_, &radio::app::Ft8Panel::sourceChanged, this,
          [](radio::app::Ft8Panel::Source source) {
            auto st = radio::ui::appSettings();
            st.setValue("ft8/source",
                        source == radio::app::Ft8Panel::Source::Microphone ? 1 : 0);
          });
}

void MainWindow::createMeters(QWidget* parent) {
  smeter_ = new SMeterWidget(parent);
  poswr_ = new PoSwrWidget(parent);
}

QWidget* MainWindow::buildLcdBand(QWidget* parent, bool compact) {
  // compact = 手机顶栏：字号/内边距收一档，376dp 高的横屏才有频谱的地儿
  auto* lcd = new QFrame(parent);
  lcd->setObjectName("lcdBand");
  // 底色/描边由 theme::styleSheet() 的 QFrame#lcdBand 统一给，
  // 这里不再重复 setStyleSheet（原来这条与全局 QSS 各写一份，改主题会漏）
  auto* lcd_lay = new QHBoxLayout(lcd);
  lcd_lay->setContentsMargins(compact ? 6 : 16, compact ? 2 : 6,
                              compact ? 6 : 16, compact ? 2 : 6);
  if (compact) lcd_lay->setSpacing(6);
  freq_label_ = new QLabel("__.__._ MHz", lcd);
  QFont mono("Cascadia Mono");
  mono.setStyleHint(QFont::Monospace);
  mono.setPointSize(compact ? 24 : 44);
  mono.setBold(true);
  freq_label_->setFont(mono);
  freq_label_->setStyleSheet(QString("color: %1; background: transparent;"
                                     " qproperty-alignment: AlignCenter;")
                                 .arg(radio::app::theme::qss(radio::app::theme::lcdFreq())));
  lcd_lay->addWidget(freq_label_, 1);
  mode_label_ = new QLabel("--", lcd);
  QFont moded = mode_label_->font();
  moded.setPointSize(compact ? 12 : 17);
  moded.setBold(true);
  mode_label_->setFont(moded);
  mode_label_->setStyleSheet(QString("color: %1; background: transparent;")
                                 .arg(radio::app::theme::qss(radio::app::theme::lcdMode())));
  mode_label_->setAlignment(Qt::AlignCenter);
  mode_label_->setMinimumWidth(compact ? 64 : 104);
  lcd_lay->addWidget(mode_label_);
  // 中继双频副显示：DUP± 时显示真实 TX 频率（offset 0x0C 读回，不猜惯例值）
  tx_label_ = new QLabel("", lcd);
  QFont txf = tx_label_->font();
  txf.setPointSize(compact ? 10 : 18);
  txf.setBold(true);
  tx_label_->setFont(txf);
  tx_label_->setStyleSheet(QString("color: %1; background: transparent;")
                               .arg(radio::app::theme::qss(radio::app::theme::lcdTx())));
  tx_label_->setAlignment(Qt::AlignCenter);
  tx_label_->setMinimumWidth(compact ? 0 : 250);
  lcd_lay->addWidget(tx_label_);
  return lcd;
}

QPushButton* MainWindow::makeBigButton(QWidget* parent, const QString& text,
                                       const QColor& c) {
  auto* b = new QPushButton(text, parent);
  b->setMinimumHeight(64);
  b->setMinimumWidth(130);
  QFont f = b->font();
  f.setPointSize(12);
  f.setBold(true);
  b->setFont(f);
  // 识别色只做底色；选中态统一走强调色（原来各文件各写一遍琥珀）
  b->setStyleSheet(QString("QPushButton { background: %1; color: %2; }"
                           "QPushButton:checked { background: %3; color: %4;"
                           " font-weight: bold; border: 2px solid %3; }")
                       .arg(radio::app::theme::qss(c),
                            radio::app::theme::qss(radio::app::theme::text()),
                            radio::app::theme::qss(radio::app::theme::accent()),
                            radio::app::theme::qss(radio::app::theme::accentInk())));
  return b;
}

void MainWindow::activateMode(const QString& id) {
  const auto spec = radio::modes::ModeRegistry::instance().find(id.toStdString());
  if (!spec) return;
  using radio::modes::ModeAction;
  switch (spec->action) {
    case ModeAction::SetCivMode:
      if (spec->civ_mode) session_.setMode(*spec->civ_mode);
      break;
    case ModeAction::OpenFt8:
      // 正常点击走按钮 toggled 接线；这里只供程序按 id 调用
      if (ft8_big_btn_) ft8_big_btn_->setChecked(!ft8_big_btn_->isChecked());
      break;
    case ModeAction::OpenAprs:
      if (aprs_big_btn_) aprs_big_btn_->setChecked(!aprs_big_btn_->isChecked());
      break;
    case ModeAction::OpenSstv: {
      SstvDialog dlg(&session_, this);
      dlg.exec();
      break;
    }
    case ModeAction::OpenDtmf: {
      DtmfDialog dlg(this);
      dlg.exec();
      break;
    }
    case ModeAction::OpenCwKeyer: {
      radio::app::CwKeyerDialog dlg(&session_, this);
      dlg.exec();
      break;
    }
    case ModeAction::None:
      break;  // dummy/插件只登记、不伪装成任何电台命令
  }
}

std::vector<QPushButton*> MainWindow::buildBigButtons(QWidget* parent) {
  // WO-276 P3：五个工作流大按键由注册表生成；新增模式只改表，不改这里。
  workflow_btns_.clear();
  for (auto& entry : radio::app::makeWorkflowModeButtons(parent)) {
    const QString id = QString::fromStdString(entry.id);
    workflow_btns_[id] = entry.button;
    const auto spec = radio::modes::ModeRegistry::instance().find(entry.id);
    const bool panel_toggle = spec && (spec->action == radio::modes::ModeAction::OpenFt8 ||
                                       spec->action == radio::modes::ModeAction::OpenAprs);
    if (!panel_toggle)
      connect(entry.button, &QPushButton::clicked, this,
              [this, id] { activateMode(id); });
  }
  aprs_big_btn_ = workflow_btns_["workflow.aprs"];
  ft8_big_btn_ = workflow_btns_["workflow.ft8"];
  sstv_big_btn_ = workflow_btns_["workflow.sstv"];
  dtmf_big_btn_ = workflow_btns_["workflow.dtmf"];
  auto* cw_big_btn_ = workflow_btns_["workflow.cw"];
  // 扫描/信号工作台原来只有桌面状态栏入口，而手机端**没有状态栏**——
  // `buildAndroidUi()` 又整体在 `#ifdef Q_OS_ANDROID` 内，于是这两个工作台
  // 在手机上根本进不去。入口落在共享的 buildBigButtons 里，两端一起补齐。
  // 标签断行要落在词界上：原来写的是 "扫描\n台"，真机上渲染成"扫描 / 台"，
  // 一个字孤零零一行很难看（这不是主题或图标造成的，是源码里的字面量）
  auto* scan_big_btn_ = makeBigButton(parent, "信道\n扫描", QColor(0x0d, 0x47, 0xa1));
  scan_big_btn_->setObjectName(QStringLiteral("bigScan"));
  scan_big_btn_->setToolTip("IQ 文件预置信道扫描：占用/SNR/频偏");
  connect(scan_big_btn_, &QPushButton::clicked, this, [this] {
    // 与桌面状态栏同口径：把 APRS 地图交给扫描台，预置信道落点能在图上标注
    radio::app::ScannerWorkbench dlg(
        this, aprs_panel_ ? aprs_panel_->mapWidget() : nullptr);
    dlg.exec();
  });
  auto* sig_big_btn_ = makeBigButton(parent, "信号\n工作台", QColor(0x00, 0x53, 0x6f));
  sig_big_btn_->setObjectName(QStringLiteral("bigSignal"));
  sig_big_btn_->setToolTip("BPSK/QPSK 合成信号：解调比特、频偏、EVM、眼图");
  connect(sig_big_btn_, &QPushButton::clicked, this, [this] {
    radio::app::SignalWorkbench dlg(this);
    dlg.exec();
  });
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  // 无 qtwebsockets 的套件（Android 6.7.3 当前形态）里连数据通路都编不出来，
  // 而手机端起停本机 Python 又无意义——所以**没有 WS 就不给这个入口**，
  // 不要让用户点进一个半残面板。
  auto* engine_big_btn_ = makeBigButton(parent, "引擎\nsidecar", QColor(0x3e, 0x27, 0x23));
  engine_big_btn_->setObjectName(QStringLiteral("bigEngine"));
  engine_big_btn_->setToolTip(
      "rigplane sidecar：连局域网里另一台机器上的实例（手机端只能走 attach）");
  connect(engine_big_btn_, &QPushButton::clicked, this, [this] {
    radio::app::SidecarDialog dlg(this);
    dlg.exec();
  });
#endif
  wsjtx_big_btn_ = makeBigButton(parent, "WSJT-X\n接入", QColor(0x1a, 0x23, 0x7e));
  wsjtx_big_btn_->setToolTip("WSJT-X UDP：解码/QSO/WSPR + Reply/Halt/FreeText");
  kanban_big_btn_ = makeBigButton(parent, "看板\nPSDR", QColor(0x2b, 0x5f, 0x77));
  kanban_big_btn_->setToolTip(
      "看板：PSDR 进度 + 备忘录（数据源：课表服务 :8787，没起会显示降级提示）");
#ifdef RADIO_SUITE_HAVE_CLUSTER
  cluster_big_btn_ = makeBigButton(parent, "集群\n点报", QColor(0x1a, 0x4f, 0x2e));
  cluster_big_btn_->setToolTip(
      "集群 band-map：DX Cluster telnet + POTA/RBN 点报，双击调谐");
#endif
  auto* voice_big_btn_ = makeBigButton(parent, "VOICE\n录音", QColor(0x4a, 0x14, 0x8c));
  voice_big_btn_->setToolTip("Voice Memory：录音/列表/播放/门禁编排发射（原厂件）");
  auto* set_big_btn_ = makeBigButton(parent, "SET\n设置", QColor(0x37, 0x47, 0x4f));
  set_big_btn_->setToolTip("Set Mode 深设置树：0x1A 0x05 菜单项读写（原厂件）");
  auto* memch_big_btn_ = makeBigButton(parent, "MEM\n信道", QColor(0x00, 0x69, 0x5c));
  memch_big_btn_->setToolTip("记忆信道：0x1A 0x00 内容读写 + 0x08 组/信道选择（原厂件）");
  auto* sat_big_btn_ = makeBigButton(parent, "卫星\n跟踪", QColor(0x1b, 0x5e, 0x20));
  sat_big_btn_->setToolTip("卫星过境/多普勒：星历缓存 + 填频（只填不发射）");
  auto* check_big_btn_ = makeBigButton(parent, "自检\n台账", QColor(0x33, 0x2a, 0x1f));
  check_big_btn_->setToolTip(
      "链路与权限台账：这台设备上每条能力是真能用、被降级还是压根没编进来");
  connect(voice_big_btn_, &QPushButton::clicked, this, [this] {
    VoiceMemoryDialog dlg(&session_, this);
    dlg.exec();
  });
  connect(set_big_btn_, &QPushButton::clicked, this, [this] {
    radio::app::SetModeDialog dlg(&session_, this);
    dlg.exec();
  });
  connect(memch_big_btn_, &QPushButton::clicked, this, [this] {
    radio::app::MemoryChannelDialog dlg(&session_, this);
    dlg.exec();
  });
  connect(check_big_btn_, &QPushButton::clicked, this, [this] {
    radio::app::SelfCheckDialog dlg([this] { return selfCheckInput(); }, this);
    dlg.exec();
  });
  connect(sat_big_btn_, &QPushButton::clicked, this, [this] {
    // 卫星页：填频只填不发射（A-2.8 口径），发射仍走 SafetyGate 两击门禁
    QDialog dlg(this);
    auto* lay = new QVBoxLayout(&dlg);
    auto* panel = new radio::app::SatellitePanel(&dlg);
    lay->addWidget(panel);
    connect(panel, &radio::app::SatellitePanel::requestFill, this,
            [this](double rx, double tx, const QString& note) {
              session_.tuneTo(static_cast<uint64_t>(rx));
              flashStatus(QString("%1：RX 已填 %2 Hz（TX 预补偿 %3 Hz，只填不发射）")
                              .arg(note)
                              .arg(rx, 0, 'f', 0)
                              .arg(tx, 0, 'f', 0),
                          false);
            });
    // W2.4：跟踪的写频由 SatelliteTracker 执行（死区/最小间隔/发射中拒写走策略层），
    // 面板只负责开与停和显示；面板一关就停，不许在看不见的地方继续写电台。
    connect(satTracker(), &radio::app::SatelliteTracker::statusChanged, panel,
            &radio::app::SatellitePanel::setTrackerStatus, Qt::UniqueConnection);
    connect(satTracker(), &radio::app::SatelliteTracker::trackingStopped, panel,
            [this, panel](const QString& reason) {
              panel->setTrackingActive(false);
              flashStatus(QString("卫星跟踪已停：%1").arg(reason), false);
            });
    connect(panel, &QObject::destroyed, this, [this] {
      if (sat_tracker_) sat_tracker_->stop("面板已关闭");
    });
    connect(panel, &radio::app::SatellitePanel::trackToggled, this,
            [this, panel](bool on) {
              auto* tr = satTracker();
              if (!on) {
                tr->stop("手动停止");
                return;
              }
              tr->start(panel->currentTle(), panel->station(),
                        panel->nominalDownlinkHz());
            });
    // 安卓全屏模态没有系统关闭钮——必须自带「关闭」，否则打开后关不掉（真机反馈）
    auto* close_row = new QHBoxLayout();
    close_row->addStretch(1);
    auto* close_btn = new QPushButton(QStringLiteral("关闭"), &dlg);
    close_btn->setMinimumSize(120, 44);  // ≥44dp 触控命中区
    close_btn->setDefault(true);
    close_btn->setAutoDefault(true);
    connect(close_btn, &QPushButton::clicked, &dlg, &QDialog::accept);
    close_row->addWidget(close_btn);
    lay->addLayout(close_row);
    dlg.setWindowTitle("卫星跟踪");
    dlg.exec();  });

  // 面板大按键切换显隐（独立顶层窗）
  // 三个面板互斥：手机上一屏放不下两扇独立窗，开一个就收掉另外两个
  const auto close_others = [this](QPushButton* keep) {
    for (auto* b : {aprs_big_btn_, wsjtx_big_btn_, ft8_big_btn_, kanban_big_btn_
#ifdef RADIO_SUITE_HAVE_CLUSTER
                  , cluster_big_btn_
#endif
                  })
      if (b && b != keep && b->isChecked()) b->setChecked(false);
  };
  aprs_big_btn_->setCheckable(true);
  connect(aprs_big_btn_, &QPushButton::toggled, this, [this, close_others](bool on) {
    if (on) close_others(aprs_big_btn_);
    aprs_panel_->setVisible(on);
    if (on) {
      aprs_panel_->raise();
      aprs_panel_->activateWindow();
      if (!aprs_panel_->isConnected()) aprs_panel_->toggleConnect();
    }
  });

  wsjtx_big_btn_->setCheckable(true);
  connect(wsjtx_big_btn_, &QPushButton::toggled, this, [this, close_others](bool on) {
    if (on) close_others(wsjtx_big_btn_);
    wsjtx_panel_->setVisible(on);
    if (on) {
      wsjtx_panel_->raise();
      wsjtx_panel_->activateWindow();
      if (!wsjtx_panel_->isListening()) wsjtx_panel_->startListening();
    }
  });

  ft8_big_btn_->setCheckable(true);
  connect(ft8_big_btn_, &QPushButton::toggled, this, [this, close_others](bool on) {
    if (on) close_others(ft8_big_btn_);
    ft8_panel_->setVisible(on);
    if (on) {
      ft8_panel_->raise();
      ft8_panel_->activateWindow();
      if (!ft8_panel_->decoding()) ft8_panel_->startDecoding();
    } else {
      ft8_panel_->stopDecoding();
    }
  });

  kanban_big_btn_->setCheckable(true);
  connect(kanban_big_btn_, &QPushButton::toggled, this, [this, close_others](bool on) {
    if (on) close_others(kanban_big_btn_);
    kanban_panel_->setVisible(on);
    if (on) {
      kanban_panel_->raise();
      kanban_panel_->activateWindow();
      kanban_panel_->refresh();
    }
  });
#ifdef RADIO_SUITE_HAVE_CLUSTER
  cluster_big_btn_->setCheckable(true);
  connect(cluster_big_btn_, &QPushButton::toggled, this, [this, close_others](bool on) {
    if (on) close_others(cluster_big_btn_);
    cluster_panel_->setVisible(on);
    if (on) {
      cluster_panel_->raise();
      cluster_panel_->activateWindow();
      cluster_panel_->start();
    } else {
      cluster_panel_->stop();
    }
  });
#endif
  // sat_big_btn_ 此前只创建+接线、没进本列表：于是它作为 parent 的子 widget
  // 落在 (0,0)（makeBigButton 设了 minimumSize 130x64，所以有实际尺寸），
  // 在真机上直接盖住面板网格第 1 列的两个入口——Android 横屏截图实测到。
  std::vector<QPushButton*> out{aprs_big_btn_,
                                scan_big_btn_,
                                sig_big_btn_,
                                sat_big_btn_,
                                wsjtx_big_btn_,
                                ft8_big_btn_,
                                kanban_big_btn_,
                                sstv_big_btn_,
                                dtmf_big_btn_,
                                voice_big_btn_,
                                cw_big_btn_,
                                set_big_btn_,
                                memch_big_btn_,
                                check_big_btn_};
#ifdef RADIO_SUITE_HAVE_SIDECAR_WS
  out.push_back(engine_big_btn_);  // 无 qtwebsockets 的套件里没有这个入口
#endif
#ifdef RADIO_SUITE_HAVE_CLUSTER
  out.push_back(cluster_big_btn_);  // 集群 band-map（无 Network 套件没入口）
#endif
  // 这里**故意不给大按键挂图标**（图标集在 app/icons.h，已接好且两端可用）：
  // 桌面右侧列宽只有 130~150px，加 20px 图标后"信号工作台"被折成三行
  // （"信号/工作/台"，桌面截图实测），手机三列够宽不受影响——同一份代码不能
  // 按平台分叉做妆点。等 P3 把这批入口换成"图标 + 名称 + 说明"的模块列表行
  // （横向有整行空间）时再接上，那时不会有折行问题。
  return out;
}

#ifdef RADIO_SUITE_HAVE_LOGBOOK
void MainWindow::createQsoWidgets(QWidget* parent,
                                  const std::function<void(QWidget*)>& place) {
  qso_call_edit_ = new QLineEdit(parent);
  qso_call_edit_->setPlaceholderText("对方呼号");
  place(qso_call_edit_);
  auto* log_btn = makeBigButton(parent, "记 QSO", QColor(0x2e, 0x7d, 0x32));
  log_btn->setMinimumHeight(48);
  place(log_btn);
  connect(log_btn, &QPushButton::clicked, this, &MainWindow::onLogQso);
  auto* adif_btn = makeBigButton(parent, "ADIF 导出", QColor(0x37, 0x47, 0x4f));
  adif_btn->setMinimumHeight(40);
  place(adif_btn);
  connect(adif_btn, &QPushButton::clicked, this, &MainWindow::onExportAdif);
}

QListWidget* MainWindow::ensureQsoList(QWidget* parent) {
  if (qso_list_) return qso_list_;
  qso_list_ = new QListWidget(parent);
  refreshQsoList();
  return qso_list_;
}

void MainWindow::wireHamlogPanels() {
  aprs_panel_->setLoginCall(hamlog_.myCallsign());
  {
    bool has = false;
    radio::aprs::LatLon pos;
    const QString grid = hamlog_.getSetting("my_grid");
    if (!grid.trimmed().isEmpty()) {
      bool ok = false;
      pos = radio::aprs::maidenheadToLatLon(grid.trimmed().toStdString(), &ok);
      has = ok;
    }
    if (!has) {
      const QString qth = hamlog_.getSetting("my_qth");
      const QStringList parts =
          qth.split(QRegularExpression("[,;\\s]+"), Qt::SkipEmptyParts);
      if (parts.size() >= 2) {
        bool ok1 = false, ok2 = false;
        const double lat = parts[0].toDouble(&ok1);
        const double lon = parts[1].toDouble(&ok2);
        if (ok1 && ok2) {
          pos = radio::aprs::LatLon{lat, lon};
          has = pos.valid();
        }
      }
    }
    aprs_panel_->setMyPosition(has, pos.lat, pos.lon);
    wsjtx_panel_->setMyGrid(grid.trimmed());
  }

  // WSJT-X 记完 QSO 直接落 HamLog（与手记 QSO 同一张 log 表）
  connect(wsjtx_panel_->client(), &radio::app::WsjtxClient::qsoLogged, this,
          [this](const radio::wsjtx::QsoLogged& logged, const QString&) {
            const auto record = radio::app::qsoFromWsjtx(logged);
            if (!hamlog_.insert(record)) {
              flashStatus("WSJT-X QSO 写入 HamLog 失败：" + hamlog_.lastError(),
                          true);
              return;
            }
            flashStatus(QString("WSJT-X QSO 已写入 HamLog：%1 %2 MHz %3")
                            .arg(record.callsign)
                            .arg(record.freq_mhz, 0, 'f', 4)
                            .arg(record.mode),
                        false);
            refreshQsoList();
          });
}
#endif

// Project Key's settings window for KDE (Qt 5 or 6, whichever KDE's look is
// installed for; see CMakeLists.txt): the rows in Rows.h, applied as they
// change, as on macOS and Windows. The values go through Fcitx5's controller on
// D-Bus to the addon (Sources/ProjectKey.cpp), which saves them, so this window,
// the GTK one (Gtk.cpp) and Fcitx5's own configuration page edit the same settings.
#include <QApplication>
#include <QCheckBox>
#include <QButtonGroup>
#include <QProgressBar>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDBusArgument>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusVariant>
#include <QFile>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QFormLayout>
#include <QKeyEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabBar>
#include <QDialog>
#include <QResizeEvent>
#include <QRubberBand>
#include <QListWidget>
#include <QScrollBar>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QToolButton>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <iterator>
#include <memory>
#include <map>
#include <set>

#include <fcitx-utils/key.h>

#include "Rows.h"
#include "common/SettingsSearch.h"
#ifdef PROJECTKEY_ADVANCED_MODEL
#include "speech/Microphone.h"
#endif
#include "Diagnostics.h"
#include "model/LearningRecords.h"
#include "Messages.h"

// One input method in a Fcitx5 group, as its controller sends it: (ss), the name and layout.
struct GroupEntry {
  QString inputMethod, layout;
};
Q_DECLARE_METATYPE(GroupEntry)

QDBusArgument& operator<<(QDBusArgument& argument, const GroupEntry& entry) {
  argument.beginStructure();
  argument << entry.inputMethod << entry.layout;
  argument.endStructure();
  return argument;
}

const QDBusArgument& operator>>(const QDBusArgument& argument, GroupEntry& entry) {
  argument.beginStructure();
  argument >> entry.inputMethod >> entry.layout;
  argument.endStructure();
  return argument;
}

using namespace ProjectKey::SettingsRows;

namespace {

QWidget* StatsCard(const StatsPage& page) {
  auto* card = new QGroupBox;
  card->setFlat(true);
  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(14, 14, 14, 14);
  layout->setSpacing(12);
  if (!page.message.empty()) {
    layout->addWidget(new QLabel(QString::fromStdString(page.message)));
    return card;
  }
  auto& data = page.view;
  auto line = [&] {
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    return row;
  };
  auto* totals = line();
  for (int i = 0; i < 3; ++i)
    totals->addWidget(new QLabel(QString("%1<br><big><b>%2</b></big>").arg(kTotals[i], QString::fromStdString(data.totals[i]))), 1);
  QString legend = "少 ";
  for (auto* color : kHeat) legend += QString("<font color='%1'>▰</font>").arg(color);
  auto* heading = line();
  heading->addWidget(new QLabel(QString("<b>%1</b>").arg(Interface::Tr("鍵盤熱力圖"))));
  heading->addStretch();
  heading->addWidget(new QLabel(legend + " 多"));
  auto* board = new QFrame;
  board->setStyleSheet("QFrame{background:#151d21;border-radius:9px}");
  auto* grid = new QVBoxLayout(board);
  grid->setContentsMargins(5, 5, 5, 5);
  grid->setSpacing(0);
  auto* group = new QButtonGroup(board);
  auto* detail = new QLabel("點選按鍵查看次數");
  for (auto& keys : data.rows) {
    auto* row = new QHBoxLayout;
    row->setSpacing(0);
    grid->addLayout(row);
    for (auto& key : keys) {
      auto* cap = new QPushButton(QString::fromStdString(key.label).replace("&", "&&"));
      cap->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
      cap->setFixedHeight(30);
      cap->setStyleSheet(QString("QPushButton{background:%1;color:%2;font-size:%3px;border:1px solid transparent;"
                                 "border-radius:4px;padding:0;margin:1px;%4} QPushButton:checked,QPushButton:hover{border-color:white}")
          .arg(key.heat < 0 ? "#20292f" : kHeat[key.heat], key.heat < 0 ? "#93a1aa" : key.heat >= 4 ? "#062f29" : "white")
          .arg(key.width > 4 ? 9 : 11)
          .arg(key.join > 0 ? "margin-bottom:0;border-bottom-right-radius:0;border-bottom:0" :
               key.join < 0 ? "margin-top:0;border-top-right-radius:0;border-top-left-radius:0;border-top:0" : ""));
      cap->setEnabled(key.heat >= 0);
      cap->setToolTip(QString::fromStdString(key.detail));
      cap->setCheckable(true);
      group->addButton(cap);
      QObject::connect(cap, &QPushButton::clicked, detail, [cap, detail] { detail->setText(cap->toolTip()); });
      if (key.selected) {
        cap->setChecked(true);
        detail->setText(cap->toolTip());
      }
      row->addWidget(cap, key.width);
    }
  }
  layout->addWidget(board);
  layout->addWidget(detail);
  if (!data.other.empty()) {
    auto* other = new QLabel(Interface::Tr("其他按鍵　") + QString::fromStdString(data.other));
    other->setWordWrap(true);
    layout->addWidget(other);
  }
  layout->addWidget(new QLabel(QString("<b>%1</b>").arg(Interface::Tr("手指負荷估算（主鍵區，不含空白鍵）"))));
  for (auto& hand : data.hands) {
    auto* row = line();
    for (int i : {1, 2}) {
      if (i == 2) row->addSpacing(24);
      row->addWidget(new QLabel(hand[0].empty() ? (i == 1 ? "左手" : "右手") : QString::fromStdString(hand[0])), 1);
      row->addWidget(new QLabel(QString::fromStdString(hand[i])));
    }
    if (hand[0].empty() && data.left >= 0) {
      auto* bar = new QProgressBar;
      bar->setRange(0, 1000);
      bar->setValue(data.left);
      bar->setFixedHeight(7);
      bar->setTextVisible(false);
      bar->setStyleSheet("QProgressBar{background:#8597ab;border:none} QProgressBar::chunk{background:#189987}");
      layout->addWidget(bar);
    }
  }
  layout->addWidget(new QLabel(QString("<b>%1</b>").arg(Interface::Tr("最近 7 個使用日 · 擊鍵數"))));
  auto* chart = line();
  for (auto& day : data.days) {
    auto* column = new QVBoxLayout;
    column->addStretch();
    auto* bar = new QFrame;
    bar->setFixedHeight(std::max(1, day.height));
    bar->setStyleSheet("background:#189987;border-radius:3px;margin:0 4px");
    for (auto* w : std::initializer_list<QWidget*>{new QLabel(QString::fromStdString(day.count)), bar, new QLabel(QString::fromStdString(day.date))}) {
      if (auto* label = qobject_cast<QLabel*>(w)) label->setAlignment(Qt::AlignCenter);
      w->setToolTip(QString::fromStdString(day.detail));
      column->addWidget(w);
    }
    chart->addLayout(column, 1);
  }
  return card;
}



// A config value as text; Fcitx5 sends each as a string inside a variant.
QString Text(const QVariant& value) {
  return value.canConvert<QDBusVariant>() ? value.value<QDBusVariant>().variant().toString() : value.toString();
}

// The addon's settings, keyed by their names in Config (Sources/ProjectKey.cpp);
// empty when Fcitx5 is not running or has no Project Key.
QVariantMap ReadConfig(QDBusInterface& controller) {
  QDBusMessage reply = controller.call("GetConfig", QString(kConfig));
  if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) return {};
  QVariant value = reply.arguments().first().value<QDBusVariant>().variant();
  return qdbus_cast<QVariantMap>(value.value<QDBusArgument>());
}

// Whether Fcitx5 took the value: it may have stopped since the window opened.
bool WriteConfig(QDBusInterface& controller, const QString& key, const QString& value) {
  // The addon merges what it is given, so one key at a time leaves the others as they are.
  QDBusMessage reply = controller.call("SetConfig", QString(kConfig), QVariant::fromValue(QDBusVariant(QVariantMap{{key, value}})));
  return reply.type() == QDBusMessage::ReplyMessage;
}

// The control has gone back to what is saved.
void Unsaved(QWidget* control) {
  QMessageBox::warning(control->window(), "Project Key 設定", Interface::Tr("無法儲存：Fcitx5 沒有回應，設定沒有改變。"));
}

// A kKey or kShortcut row's button: once clicked, the first key pressed or released that the row
// takes (RecordedKey) becomes its key; Escape gives up.
class KeyButton : public QPushButton {
 public:
  KeyButton(QDBusInterface& controller, QString key, bool shortcut) : controller_(controller), key_(std::move(key)), shortcut_(shortcut) {
    connect(this, &QPushButton::clicked, this, [this] {
      recording_ = true;
      setText(QString::fromStdString(Interface::Label(RecordingLabel(false, false, false, false))));
      grabKeyboard();
    });
  }
  void show(const QString& name) {
    name_ = name;
    setText(QString::fromStdString(Interface::Label(KeyLabel(name.toStdString()))));
  }

 protected:
  void keyPressEvent(QKeyEvent* event) override {
    if (!recording_) return QPushButton::keyPressEvent(event);
    record(event, false);
  }
  void keyReleaseEvent(QKeyEvent* event) override {
    if (!recording_) return QPushButton::keyReleaseEvent(event);
    if (event->key() != Qt::Key_Escape) record(event, true);
  }

 private:
  void record(QKeyEvent* event, bool released) {
    QString name;
    if (event->key() != Qt::Key_Escape) {
      // Qt gives the X keysym as the native key, on Wayland too.
      std::string keysym = fcitx::Key::keySymToString(static_cast<fcitx::KeySym>(event->nativeVirtualKey()));
      static const std::set<int> kModifiers = {Qt::Key_Shift, Qt::Key_Control, Qt::Key_Alt, Qt::Key_Meta, Qt::Key_AltGr,
                                               Qt::Key_Super_L, Qt::Key_Super_R, Qt::Key_Hyper_L, Qt::Key_Hyper_R};
      Qt::KeyboardModifiers held = event->modifiers();
      bool types = !event->text().isEmpty() && event->text()[0].isPrint();
      name = QString::fromStdString(RecordedKey(shortcut_, keysym, kModifiers.count(event->key()) > 0, released, types,
                                                held & Qt::ControlModifier, held & Qt::AltModifier, held & Qt::MetaModifier,
                                                held & Qt::ShiftModifier));
      if (name.isEmpty()) {
        // The modifiers held once this event is through: whether the platform counts the key's own varies.
        auto holds = [&](Qt::KeyboardModifier modifier, std::initializer_list<int> keys) {
          bool own = std::find(keys.begin(), keys.end(), event->key()) != keys.end();
          return own ? !released : bool(held & modifier);
        };
        return setText(QString::fromStdString(RecordingLabel(holds(Qt::ControlModifier, {Qt::Key_Control}), holds(Qt::AltModifier, {Qt::Key_Alt}),
                                                             holds(Qt::MetaModifier, {Qt::Key_Meta, Qt::Key_Super_L, Qt::Key_Super_R}),
                                                             holds(Qt::ShiftModifier, {Qt::Key_Shift}))));
      }
    }
    recording_ = false;
    releaseKeyboard();
    if (name.isEmpty()) return show(name_);
    if (WriteConfig(controller_, key_, name)) return show(name);
    show(name_);
    Unsaved(this);
  }

  QDBusInterface& controller_;
  QString key_, name_;
  bool shortcut_;
  bool recording_ = false;
};

bool ParseQtManifest(const QByteArray& bytes, ReleaseManifest& out) {
  QJsonDocument doc = QJsonDocument::fromJson(bytes);
  auto text = [](const QJsonObject& object, const char* name) { return object.value(name).toString().toStdString(); };
  if (doc.isArray()) {
    for (const QJsonValue& v : doc.array()) {
      QJsonObject r = v.toObject();
      GitHubRelease release;
      release.draft = r.value("draft").toBool();
      release.prerelease = r.value("prerelease").toBool();
      release.tag = text(r, "tag_name");
      release.htmlUrl = text(r, "html_url");
      release.publishedAt = text(r, "published_at");
      release.body = text(r, "body");
      for (const QJsonValue& av : r.value("assets").toArray()) {
        QJsonObject a = av.toObject();
        if (a.value("name").toString() == "install.sh") {
          release.installShUrl = text(a, "browser_download_url");
          release.installShDigest = text(a, "digest");
        }
      }
      AddRelease(out, release);
    }
    return !out.latest.empty();
  }
  QJsonObject obj = doc.object();
  if (obj.isEmpty()) return false;
  out.latest = text(obj, "tag_name");
  if (out.latest.empty()) out.latest = text(obj, "latest");
  if (out.latest.starts_with('v')) out.latest.erase(0, 1);
  out.htmlUrl = text(obj, "html_url");
  for (const QJsonValue& av : obj.value("assets").toArray()) {
    QJsonObject a = av.toObject();
    if (a.value("name").toString() == "install.sh") {
      out.installShUrl = text(a, "browser_download_url");
      out.installShDigest = text(a, "digest");
    }
  }
  for (const QJsonValue& v : obj.value("releases").toArray()) {
    QJsonObject r = v.toObject();
    ChangelogRelease rel;
    rel.version = text(r, "version");
    rel.date = text(r, "date");
    rel.summary = text(r, "summary");
    rel.url = text(r, "url");
    for (const QJsonValue& sv : r.value("sections").toArray()) {
      QJsonObject so = sv.toObject();
      ChangelogSection sec;
      sec.title = text(so, "title");
      for (const QJsonValue& iv : so.value("items").toArray()) {
        std::string item = iv.toString().toStdString();
        if (!item.empty()) sec.items.push_back(std::move(item));
      }
      if (!sec.items.empty()) rel.sections.push_back(std::move(sec));
    }
    if (!rel.version.empty()) out.releases.push_back(std::move(rel));
  }
  return !out.latest.empty() || !out.releases.empty();
}

std::vector<ChangelogRelease> LoadQtBundledChangelog() {
  std::filesystem::path path = BundledChangelogPath();
  if (path.empty()) return {};
  QFile file(QString::fromStdString(path.string()));
  if (!file.open(QIODevice::ReadOnly)) return {};
  ReleaseManifest manifest;
  ParseQtManifest(file.readAll(), manifest);
  return manifest.releases;
}

QWidget* BuildQtReleaseBody(const ChangelogRelease& rel, bool indented = true) {
  auto* body = new QWidget;
  auto* box = new QVBoxLayout(body);
  box->setContentsMargins(indented ? 18 : 0, 4, indented ? 8 : 0, indented ? 8 : 0);
  box->setSpacing(4);
  for (const auto& sec : rel.sections) {
    if (!sec.title.empty()) {
      auto* h = new QLabel(QString::fromStdString(sec.title));
      QFont f = h->font();
      f.setBold(true);
      h->setFont(f);
      box->addWidget(h);
    }
    for (const std::string& item : sec.items) {
      auto* line = new QLabel(QString::fromStdString("• " + item));
      line->setWordWrap(true);
      box->addWidget(line);
    }
  }
  if (!rel.url.empty() && rel.url.rfind("https://", 0) == 0) {
    auto* link = new QLabel(QString("<a href=\"%1\">在 GitHub 查看完整發行說明</a>").arg(QString::fromStdString(rel.url).toHtmlEscaped()));
    link->setOpenExternalLinks(true);
    box->addWidget(link);
  }
  return body;
}

struct QtUpdateUI {
  QNetworkAccessManager* network = nullptr;
  QLabel* title = nullptr;
  QLabel* subtitle = nullptr;
  QHBoxLayout* actions = nullptr;
  QVBoxLayout* whatsNewBox = nullptr;
  QVBoxLayout* historyBox = nullptr;
  std::string installShUrl;
  std::string installShDigest;
  bool checking = false;
  bool updating = false;
};

void ClearLayout(QLayout* layout) {
  while (QLayoutItem* item = layout->takeAt(0)) {
    if (QWidget* w = item->widget()) w->deleteLater();
    delete item;
  }
}

void PopulateQtHistory(QtUpdateUI* ui, const std::vector<ChangelogRelease>& releases) {
  ClearLayout(ui->historyBox);
  for (const auto& rel : releases) {
    auto* card = new QFrame;
    card->setFrameShape(QFrame::StyledPanel);
    auto* v = new QVBoxLayout(card);
    v->setContentsMargins(8, 6, 8, 6);
    v->setSpacing(4);

    QString headerText = QString::fromStdString("v" + rel.version);
    if (rel.version == PROJECTKEY_VERSION) headerText += Interface::Tr("（目前版本）");
    if (!rel.date.empty()) headerText += QString::fromStdString(" · " + rel.date);
    auto* toggle = new QToolButton;
    toggle->setText(headerText);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setArrowType(Qt::RightArrow);
    toggle->setCheckable(true);
    toggle->setAutoRaise(true);
    toggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    QFont tf = toggle->font();
    tf.setBold(true);
    toggle->setFont(tf);
    v->addWidget(toggle);

    if (!rel.summary.empty()) {
      auto* sum = new QLabel(QString::fromStdString(rel.summary));
      sum->setWordWrap(true);
      QPalette pal = sum->palette();
      pal.setColor(QPalette::WindowText, pal.color(QPalette::PlaceholderText));
      sum->setPalette(pal);
      sum->setContentsMargins(20, 0, 0, 0);
      v->addWidget(sum);
    }

    QWidget* body = BuildQtReleaseBody(rel);
    body->setVisible(false);
    v->addWidget(body);

    QObject::connect(toggle, &QToolButton::toggled, body, [toggle, body](bool open) {
      toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
      body->setVisible(open);
    });
    ui->historyBox->addWidget(card);
  }
}

void CheckForUpdateQt(QtUpdateUI* ui);

void RunQtUpdate(QtUpdateUI* ui, const std::string& command, const QString& note, const QString& updatedSettings) {
  if (ui->updating) return;
  if (command.empty()) {
    ui->title->setText(Interface::Tr("無法驗證更新來源"));
    ui->subtitle->setText(Interface::Tr("缺少有效的更新連結或 SHA-256 校驗碼，請至 GitHub 手動更新"));
    return;
  }
  ui->updating = true;
  ClearLayout(ui->actions);
  ClearLayout(ui->whatsNewBox);
  ui->title->setText(Interface::Tr("正在更新…"));
  ui->subtitle->setText(note);

  auto* bar = new QProgressBar;
  bar->setRange(0, 0);  // indeterminate pulse while install.sh / brew runs
  bar->setTextVisible(false);
  bar->setMaximumHeight(6);
  auto* logLine = new QLabel(Interface::Tr("準備開始更新…"));
  QPalette pal = logLine->palette();
  pal.setColor(QPalette::WindowText, pal.color(QPalette::PlaceholderText));
  logLine->setPalette(pal);
  QFont cf = logLine->font();
  cf.setPointSizeF(cf.pointSizeF() * 0.9);
  logLine->setFont(cf);
  ui->whatsNewBox->addWidget(bar);
  ui->whatsNewBox->addWidget(logLine);

  std::filesystem::path logPath = UpdateLogPath();
  std::error_code ec;
  std::filesystem::create_directories(logPath.parent_path(), ec);
  auto logFile = std::make_shared<std::ofstream>(logPath, std::ios::trunc);

  // Do not parent to the settings window so closing it never kills an active system upgrade mid-install.
  auto* update = new QProcess;
  update->setProcessChannelMode(QProcess::MergedChannels);
  QPointer<QLabel> guardTitle(ui->title);
  QPointer<QLabel> guardLog(logLine);
  QObject::connect(update, &QProcess::readyReadStandardOutput, update, [update, ui, guardTitle, guardLog, logFile] {
    while (update->canReadLine()) {
      QByteArray raw = update->readLine();
      if (logFile && logFile->is_open()) {
        logFile->write(raw.constData(), raw.size());
        logFile->flush();
      }
      std::string line = StripAnsiAndTrim(std::string_view(raw.constData(), static_cast<size_t>(raw.size())));
      if (!line.empty() && guardTitle && ui->updating) {
        if (line.rfind("==> ", 0) == 0) {
          std::string step = TrimSpaces(line.substr(4));
          if (!step.empty()) ui->subtitle->setText(QString::fromStdString(step));
        }
        if (guardLog) guardLog->setText(guardLog->fontMetrics().elidedText(QString::fromStdString(line), Qt::ElideRight, 420));
      }
    }
  });
  QObject::connect(update, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), update,
                   [update, ui, guardTitle, bar, guardLog, updatedSettings](int code, QProcess::ExitStatus status) {
    update->deleteLater();
    if (!guardTitle) {
      if (status == QProcess::NormalExit && code == 0) {
        QDBusInterface(kFcitx, "/controller", "org.fcitx.Fcitx.Controller1").call("Restart");
      }
      return;
    }
    ui->updating = false;
    if (status != QProcess::NormalExit || code != 0) {
      ClearLayout(ui->whatsNewBox);
      ui->title->setText(Interface::Tr("無法更新"));
      ui->subtitle->setText(Interface::Tr("詳細記錄在 ~/.cache/projectkey-update.log"));
      auto* retry = new QPushButton(Interface::Tr("重試"));
      QObject::connect(retry, &QPushButton::clicked, ui->title, [ui] { CheckForUpdateQt(ui); });
      ui->actions->addWidget(retry);
      return;
    }
    bar->setRange(0, 100);
    bar->setValue(100);
    if (guardLog) guardLog->setText(Interface::Tr("更新完成，正在重新啟動 Fcitx5…"));
    QDBusInterface(kFcitx, "/controller", "org.fcitx.Fcitx.Controller1").call("Restart");
    QString bin = updatedSettings.isEmpty() ? QString("projectkey-settings") : updatedSettings;
    if (!QProcess::startDetached(bin, {})) {
      ui->title->setText(Interface::Tr("已更新完成"));
      ui->subtitle->setText(Interface::Tr("請重新開啟設定視窗"));
      return;
    }
    QApplication::quit();
  });
  QObject::connect(update, &QProcess::errorOccurred, update, [update, ui, guardTitle](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
      update->deleteLater();
      if (!guardTitle) return;
      ui->updating = false;
      ClearLayout(ui->whatsNewBox);
      ui->title->setText(Interface::Tr("無法啟動更新"));
    }
  });
  update->start("/bin/sh", {"-c", QString::fromStdString(command)});
}

void ApplyQtUpdateResult(QtUpdateUI* ui, const ReleaseManifest& manifest, bool ok) {
  ui->checking = false;
  ClearLayout(ui->actions);
  ClearLayout(ui->whatsNewBox);
  if (!manifest.releases.empty()) PopulateQtHistory(ui, manifest.releases);
  if (!ok || manifest.latest.empty()) {
    ui->title->setText(Interface::Tr("無法檢查更新"));
    ui->subtitle->setText(Interface::Tr("無法連線至更新伺服器或達到查詢上限"));
    auto* retry = new QPushButton(Interface::Tr("重試"));
    QObject::connect(retry, &QPushButton::clicked, ui->title, [ui] { CheckForUpdateQt(ui); });
    ui->actions->addWidget(retry);
    auto* dl = new QPushButton(Interface::Tr("下載頁"));
    QObject::connect(dl, &QPushButton::clicked, ui->title, [] { QDesktopServices::openUrl(QUrl(kReleasesPage)); });
    ui->actions->addWidget(dl);
    return;
  }
  if (IsNewerThanInstalled(manifest.latest)) {
    std::filesystem::path brew = HomebrewPrefix();
    QString latest = QString::fromStdString(manifest.latest);
    ui->title->setText(Interface::Tr("有新版本可更新 v") + latest);
    ui->subtitle->setText(QString(Interface::Tr("目前版本 v")).append("%1 · %2").arg(PROJECTKEY_VERSION, Interface::Tr(brew.empty() ? "透過 install.sh（pkexec）升級" : "由 Homebrew 管理")));
    ui->installShUrl = manifest.installShUrl;
    ui->installShDigest = manifest.installShDigest;
    auto* btn = new QPushButton(Interface::Tr("更新到 ") + latest);
    QObject::connect(btn, &QPushButton::clicked, ui->title, [ui] {
      std::filesystem::path brew = HomebrewPrefix();
      if (!brew.empty()) {
        RunQtUpdate(ui, UpdateCommand(brew), Interface::Tr("Homebrew 從原始碼建置，約需幾分鐘…"), QString::fromStdString(UpdatedSettings(brew)));
      } else {
        RunQtUpdate(ui, ScriptUpdateCommand(ui->installShUrl, ui->installShDigest),
                    Interface::Tr("正在透過 install.sh 更新（可能需要輸入系統密碼）…"), "");
      }
    });
    ui->actions->addWidget(btn);
    if (brew.empty()) {
      auto* copy = new QPushButton(Interface::Tr("複製指令"));
      QObject::connect(copy, &QPushButton::clicked, copy, [copy] {
        QGuiApplication::clipboard()->setText(kInstallCommand);
        copy->setText(Interface::Tr("已複製"));
      });
      ui->actions->addWidget(copy);
    }
    for (const auto& rel : manifest.releases) {
      if (rel.version == manifest.latest) {
        auto* hdr = new QLabel(QString::fromStdString("v" + rel.version + " " + Interface::Tr("新版有什麼")));
        QFont f = hdr->font();
        f.setBold(true);
        hdr->setFont(f);
        ui->whatsNewBox->addWidget(hdr);
        ui->whatsNewBox->addWidget(BuildQtReleaseBody(rel, false));
        break;
      }
    }
  } else {
    ui->title->setText(QString(Interface::Tr("已是最新版本 v")).append("%1").arg(PROJECTKEY_VERSION));
    ui->subtitle->setText(Interface::Tr("目前沒有可用的更新"));
    auto* check = new QPushButton(Interface::Tr("檢查更新"));
    QObject::connect(check, &QPushButton::clicked, ui->title, [ui] { CheckForUpdateQt(ui); });
    ui->actions->addWidget(check);
  }
}

void FetchQtUpdate(QtUpdateUI* ui, const char* url, bool fallbackToGitHub) {
  QNetworkRequest request{QUrl(url)};
  request.setHeader(QNetworkRequest::UserAgentHeader, "ProjectKey");
  QNetworkReply* reply = ui->network->get(request);
  QObject::connect(reply, &QNetworkReply::finished, ui->title, [reply, ui, fallbackToGitHub] {
    reply->deleteLater();
    ReleaseManifest manifest;
    bool ok = reply->error() == QNetworkReply::NoError && ParseQtManifest(reply->readAll(), manifest) && !manifest.latest.empty();
    if (!ok && fallbackToGitHub) {
      FetchQtUpdate(ui, kReleases, false);
      return;
    }
    ApplyQtUpdateResult(ui, manifest, ok);
  });
}

void CheckForUpdateQt(QtUpdateUI* ui) {
  if (ui->checking || ui->updating) return;
  ui->checking = true;
  ClearLayout(ui->actions);
  ClearLayout(ui->whatsNewBox);
  ui->title->setText(Interface::Tr("正在檢查更新…"));
  ui->subtitle->setText(QString(Interface::Tr("目前版本 v")).append("%1").arg(PROJECTKEY_VERSION));
  FetchQtUpdate(ui, kAllReleases, true);
}

void CheckForModels(QNetworkAccessManager& network, QLabel* label, const AddOn* addOn, std::function<void(bool)> showRemove, bool automatic);

void ModelsFailure(QNetworkAccessManager& network, QLabel* label, const AddOn* addOn, std::function<void(bool)> showRemove, bool checking) {
  if (!addOn) return label->setText(Interface::Tr("無法下載"));
  QString message = checking ? QString::fromStdString(Interface::Label(InstalledAddOnText(*addOn))) + "<br>" + Interface::Tr("檢查失敗")
                             : QString(Interface::Tr("下載失敗"));
  message += QString(" <a href=\"#\">%1</a>").arg(Interface::Tr("重試"));
  label->setText(message.replace("\n", "<br>"));
  QObject::connect(label, &QLabel::linkActivated, label, [&network, label, addOn, showRemove] {
    auto callback = showRemove;
    QObject::disconnect(label, &QLabel::linkActivated, nullptr, nullptr);
    label->setText(Interface::Tr("檢查中…"));
    CheckForModels(network, label, addOn, callback, false);
  });
}

// A models or, on an add-on's row (Rows.h), add-on download in progress, one file after another;
// it lives as long as the label. the row controls removal.
struct ModelsDownload : QObject {
  ModelsDownload(QNetworkAccessManager& network, QLabel* label, NewerModels models, ModelsStage stage, const AddOn* addOn,
                 std::function<void(bool)> showRemove)
      : QObject(label), network(network), label(label), models(std::move(models)), stage(std::move(stage)), addOn(addOn),
        showRemove(std::move(showRemove)) {}

  void fail() {
    stage.abandon();
    if (showRemove && addOn) showRemove(CanRemoveAddOn(*addOn));
    ModelsFailure(network, label, addOn, showRemove, false);
    deleteLater();
  }

  void next() {
    if (index == models.files.size()) {
      if (!stage.finish()) return fail();
      QDBusInterface(kFcitx, "/projectkey", "org.projectkey.Engine").call("ReloadModels");
      label->setText(QString::fromStdString(addOn ? Interface::Label(InstalledAddOnText(*addOn)) : Interface::Label(InstalledModelsText())));
      if (showRemove) showRemove(true);
      deleteLater();
      return;
    }
    ModelsFile file = models.files[index];
    auto* out = new QFile(QString::fromStdString((stage.path / file.name).string()), this);
    if (!out->open(QIODevice::WriteOnly)) return fail();
    auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
    QNetworkRequest request{QUrl(QString::fromStdString(file.url))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "ProjectKey");
    QNetworkReply* reply = network.get(request);
    auto save = [reply, out, hash] {
      QByteArray data = reply->readAll();
      if (out->write(data) != data.size()) {
        reply->abort();
        return;
      }
      hash->addData(data);
    };
    QObject::connect(reply, &QNetworkReply::readyRead, this, save);
    QObject::connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64) {
      label->setText(QString(Interface::Tr("下載中 ")).append("%1%").arg((done + received) * 100 / std::max(1LL, models.bytes())));
    });
    QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, out, hash, save, file] {
      reply->deleteLater();
      save();
      bool written = out->error() == QFileDevice::NoError && out->flush() && out->size() == file.size;
      out->close();
      if (reply->error() != QNetworkReply::NoError || !written || "sha256:" + hash->result().toHex().toStdString() != file.digest) {
        return fail();
      }
      done += file.size;
      index++;
      next();
    });
  }

  QNetworkAccessManager& network;
  QLabel* label;
  NewerModels models;
  ModelsStage stage;
  const AddOn* addOn;  // null for the 選字模型
  std::function<void(bool)> showRemove;
  size_t index = 0;
  long long done = 0;
};

// Offers the newest models release, or with addOn that add-on's (Rows.h), as a link that
// downloads it, or with automatic downloads it at once; hide removal while writing.
void CheckForModels(QNetworkAccessManager& network, QLabel* label, const AddOn* addOn = nullptr, std::function<void(bool)> showRemove = nullptr,
                    bool automatic = false) {
  auto* reply = network.findChild<QNetworkReply*>("projectkey-releases");
  if (!reply || reply->isFinished()) {
    QNetworkRequest request{QUrl(kAllReleases)};
    request.setHeader(QNetworkRequest::UserAgentHeader, "ProjectKey");
    reply = network.get(request);
    reply->setObjectName("projectkey-releases");
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
  }
  QObject::connect(reply, &QNetworkReply::finished, label, [&network, reply, label, addOn, showRemove, automatic] {
    // Leave the response available to the other rows sharing this request.
    std::vector<ModelsRelease> releases;
    for (const QJsonValue& value : QJsonDocument::fromJson(reply->peek(reply->bytesAvailable())).array()) {
      QJsonObject release = value.toObject();
      ModelsRelease parsed{release.value("tag_name").toString().toStdString(), release.value("draft").toBool(), {}};
      for (const QJsonValue& asset : release.value("assets").toArray()) {
        QJsonObject file = asset.toObject();
        if (!file.value("digest").isString()) continue;
        parsed.files.push_back({file.value("name").toString().toStdString(), file.value("digest").toString().toStdString(),
                                file.value("browser_download_url").toString().toStdString(),
                                static_cast<long long>(file.value("size").toDouble())});
      }
      releases.push_back(std::move(parsed));
    }
    NewerModels newer = addOn ? FindNewerAddOn(releases, *addOn) : FindNewerModels(releases);
    if (newer.date.empty()) {
      if (addOn && AddOnVersion(*addOn).empty()) ModelsFailure(network, label, addOn, showRemove, true);
      else if (addOn) label->setText(QString::fromStdString(Interface::Label(InstalledAddOnText(*addOn))));
      return;
    }
    auto start = [&network, label, newer, addOn, showRemove] {
      auto stage = StartModels(newer.date, addOn ? addOn->downloaded() : DownloadedModels());
      if (!stage.lock) return ModelsFailure(network, label, addOn, showRemove, false);
      if (showRemove) showRemove(false);
      label->setText(Interface::Tr("下載中 0%"));
      (new ModelsDownload(network, label, newer, std::move(stage), addOn, showRemove))->next();
    };
    if (automatic) return start();
    label->setText(QString("<a href=\"#\">%1 %2（%3 MB）</a>").arg(QString::fromStdString(Interface::Label(DownloadAction(addOn))), QString::fromStdString(newer.date)).arg(newer.bytes() / 1000000));
    QObject::connect(label, &QLabel::linkActivated, label, [label, start] {
      QObject::disconnect(label, &QLabel::linkActivated, nullptr, nullptr);
      start();
    });
  });
}

#ifdef PROJECTKEY_ADVANCED_MODEL
// 進階模型 or 語音模型: its version or a link that downloads a newer one, and 移除 once one is downloaded;
// changed() after a download or removal, as some rows show only with both speech models (ShowRow).
QWidget* AddOnRow(QNetworkAccessManager& network, const AddOn& addOn, std::function<void()> changed) {
  auto* advanced = new QWidget;
  auto* advancedLayout = new QHBoxLayout(advanced);
  advancedLayout->setContentsMargins(0, 0, 0, 0);
  auto* advancedText = new QLabel(QString::fromStdString(Interface::Label(InstalledAddOnText(addOn))));
  auto* remove = new QPushButton("移除");
  remove->setVisible(CanRemoveAddOn(addOn));
  advancedLayout->addWidget(advancedText);
  advancedLayout->addWidget(remove);
  advancedLayout->addStretch();
  auto offerAdvanced = [&network, &addOn, advancedText, remove, changed] {
    QObject::disconnect(advancedText, &QLabel::linkActivated, nullptr, nullptr);  // an offer from before a removal
    CheckForModels(network, advancedText, &addOn, [remove, changed](bool visible) {
      remove->setVisible(visible);
      changed();
    });
  };
  offerAdvanced();
  QObject::connect(remove, &QPushButton::clicked, [&addOn, remove, advancedText, offerAdvanced, changed] {
    QMessageBox question(QMessageBox::Question, remove->window()->windowTitle(), Interface::Tr(addOn.removeTitle), QMessageBox::NoButton, remove->window());
    question.setInformativeText(Interface::Tr(addOn.removeBody));
    QPushButton* removeButton = question.addButton(Interface::Tr("移除"), QMessageBox::DestructiveRole);
    question.setDefaultButton(question.addButton(Interface::Tr("取消"), QMessageBox::RejectRole));
    question.exec();
    if (question.clickedButton() != removeButton) return;
    bool removed = RemoveAddOn(addOn);
    QDBusInterface(kFcitx, "/projectkey", "org.projectkey.Engine").call("ReloadModels");
    if (!removed) return advancedText->setText(Interface::Tr("無法移除"));
    remove->setVisible(false);
    advancedText->setText(QString::fromStdString(Interface::Label(InstalledAddOnText(addOn))));
    changed();
    offerAdvanced();
  });
  return advanced;
}
#endif

// A label in the dimmed (placeholder) color, set as its text color: with setForegroundRole(PlaceholderText),
// Qt 5.15.3 (Ubuntu 22.04) draws no text at all.
QLabel* DimLabel(const QString& text) {
  auto* label = new QLabel(text);
  QPalette palette = label->palette();
  palette.setColor(QPalette::WindowText, palette.color(QPalette::PlaceholderText));
  label->setPalette(palette);
  return label;
}

// A kThemeColor row: a round button for each swatch (ThemeSwatches), and the chosen one's name
// under them. The last opens a color dialog for 自訂.
class ThemeColorField : public QWidget {
 public:
  ThemeColorField(QDBusInterface& controller, const Row& row) : controller_(controller), row_(row), order_(ThemeSwatches(row)) {
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    auto* buttons = new QHBoxLayout;
    buttons->setSpacing(6);
    for (int swatch : order_) {
      auto* button = new QToolButton;
      button->setCheckable(true);
      button->setFixedSize(22, 22);
      button->setToolTip(row.values[swatch]);
      button->setAccessibleName(row.values[swatch]);
      connect(button, &QToolButton::clicked, this, [this, swatch] {
        if (swatch == ProjectKey::Metrics::Colors::kCustomTheme) return pickCustom();
        choose(swatch);
      });
      buttons->addWidget(button);
      swatches_.push_back(button);
    }
    buttons->addStretch();
    column->addLayout(buttons);
    name_ = DimLabel(QString());
    column->addWidget(name_);
  }

  void show(const QVariantMap& config) {
    QString choice = Text(config.value(row_.key));
    choice_ = 0;
    for (size_t i = 0; i < row_.values.size(); i++) {
      if (choice == row_.values[i]) choice_ = static_cast<int>(i);
    }
    custom_ = CustomThemeColor(Text(config.value(QString::fromStdString(CustomColorKey(row_)))).toStdString());
    refresh();
  }

 private:
  void choose(int choice) {
    if (WriteConfig(controller_, row_.key, row_.values[choice])) {
      choice_ = choice;
    } else {
      Unsaved(this);
    }
    refresh();
  }

  void pickCustom() {
    refresh();  // the click checked it before any color is picked
    QColor color = QColorDialog::getColor(QColor::fromRgb(custom_), window());
    if (!color.isValid()) return;
    if (!WriteConfig(controller_, QString::fromStdString(CustomColorKey(row_)), color.name())) return Unsaved(this);
    custom_ = color.rgb() & 0xffffff;
    choose(ProjectKey::Metrics::Colors::kCustomTheme);
  }

  // A filled circle, ringed when chosen; 自訂 shows its color once one is picked (the default,
  // teal, is not), and a + until then.
  void refresh() {
    using namespace ProjectKey::Metrics::Colors;
    auto rgb = [](uint32_t color) { return QColor::fromRgb(color).name(); };
    auto filled = [](const QString& fill, const QString& ring) {
      return QString("QToolButton { border: 2px solid transparent; border-radius: 11px; padding: 2px; background: %1; background-clip: content; }"
                     "QToolButton:checked { border-color: %2; }").arg(fill, ring);
    };
    bool picked = choice_ == kCustomTheme || custom_ != kAccent;
    for (size_t i = 0; i < order_.size(); i++) {
      int swatch = order_[i];
      QToolButton* button = swatches_[i];
      if (swatch == kSystemTheme) {
        button->setStyleSheet(filled("qconicalgradient(cx: 0.5, cy: 0.5, angle: 90, stop: 0 #ff5f57, stop: 0.2 #febc2e, "
                                     "stop: 0.4 #28c840, stop: 0.6 #0a84ff, stop: 0.8 #bf5af2, stop: 1 #ff5f57)",
                                     "#8a8a8e"));
      } else if (swatch == kFollowTheme) {
        button->setText(QString());
        button->setStyleSheet("QToolButton { border: 1px solid palette(mid); border-radius: 11px; "
                              "background: qradialgradient(cx: 0.5, cy: 0.5, radius: 0.5, fx: 0.5, fy: 0.5, "
                              "stop: 0 palette(mid), stop: 0.3 palette(mid), stop: 0.35 transparent); }"
                              "QToolButton:checked { border-width: 2px; }");
      } else if (swatch == kMonochrome) {
        button->setText(QString());
        button->setStyleSheet(filled("#e8ecee", "#8a8a8e"));
      } else if (swatch == kCustomTheme && !picked) {
        QPixmap plus(10, 10);
        plus.fill(Qt::transparent);
        QPainter painter(&plus);
        painter.setPen(QPen(button->palette().mid(), 2, Qt::SolidLine, Qt::FlatCap));
        painter.drawLine(1, 5, 9, 5);
        painter.drawLine(5, 1, 5, 9);
        painter.end();
        button->setIconSize(plus.size());
        button->setIcon(QIcon(plus));
        button->setStyleSheet("QToolButton { border: 1px solid palette(mid); border-radius: 11px; color: palette(mid); }"
                              "QToolButton:checked { border-width: 2px; }");
      } else {
        QString color = rgb(swatch == kCustomTheme ? custom_ : ThemeOf(swatch).accent);
        button->setIcon(QIcon());
        button->setStyleSheet(filled(color, color));
      }
      button->setChecked(swatch == choice_);
    }
    name_->setText(QString::fromStdString(ThemeColorName(row_.values[choice_], choice_, custom_)));
  }

  QDBusInterface& controller_;
  const Row& row_;
  std::vector<int> order_;  // ThemeSwatches
  std::vector<QToolButton*> swatches_;
  QLabel* name_;
  int choice_ = 0;
  uint32_t custom_ = 0;
};

// The input method group in use: its name, default layout and input methods; no name when
// Fcitx5 is not running.
struct InputMethodGroup {
  QString name, layout;
  QList<GroupEntry> entries;
  bool has(const char* inputMethod) const {
    return std::any_of(entries.begin(), entries.end(), [inputMethod](const GroupEntry& entry) { return entry.inputMethod == inputMethod; });
  }
};

InputMethodGroup CurrentGroup(QDBusInterface& controller) {
  QDBusReply<QString> name = controller.call("CurrentInputMethodGroup");
  if (!name.isValid()) return {};
  QDBusMessage info = controller.call("InputMethodGroupInfo", name.value());
  if (info.type() != QDBusMessage::ReplyMessage || info.arguments().size() < 2) return {};
  return {name.value(), info.arguments()[0].toString(), qdbus_cast<QList<GroupEntry>>(info.arguments()[1])};
}

// The window after installing (--welcome); see kInputMethod in Rows.h.
// 學習紀錄: what the addon learned, listed from its files and deleted from them
// (core/engine/model/LearningRecords.h); the addon reads a changed file again on its own.
namespace LearningRecords = ProjectKey::LearningRecords;

// Of the most typed, only so many are listed; the search finds the rest.
constexpr size_t kTypedListed = 200;

QString ReadingText(const std::string& reading) { return QString::fromStdString(reading).replace('-', ' '); }

bool Matches(const LearningRecords::Choice& choice, const QString& query) {
  return QString::fromStdString(choice.word).contains(query) || ReadingText(choice.reading).contains(query);
}
bool Matches(const LearningRecords::Typed& typed, const QString& query) { return QString::fromStdString(typed.text).contains(query); }

QString TrArg(const char* source, size_t number) { return QString::fromUtf8(Interface::Tr(source)).replace("%s", QString::number(number)); }

void ShowLearningRecords(QWidget* parent) {
  // Without a parent, so TranslateWindow, which walks the settings window, never takes a learned word for a message.
  auto* dialog = new QDialog;
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowModality(Qt::ApplicationModal);
  dialog->setWindowTitle(Interface::Tr("學習紀錄"));
  dialog->resize(520, 600);
  if (parent) dialog->move(parent->window()->geometry().center() - QPoint(260, 300));

  struct State {
    std::filesystem::path folder = UserData();
    std::vector<LearningRecords::Choice> choices = LearningRecords::Choices(folder);
    std::vector<LearningRecords::Typed> typed = LearningRecords::TypedText(folder);
    void reload() {
      choices = LearningRecords::Choices(folder);
      typed = LearningRecords::TypedText(folder);
    }
  };
  ProjectKey::LearningFile::lastFailure = nullptr;
  auto state = std::make_shared<State>();
  if (auto reason = ProjectKey::LearningFile::lastFailure) {
    QMessageBox::warning(parent, Interface::Tr("學習紀錄"), Interface::Tr(reason));
    delete dialog;
    return;
  }

  auto* tabs = new QTabBar;
  tabs->addTab(Interface::Tr("選字紀錄"));
  tabs->addTab(Interface::Tr("常用字串"));
  tabs->setExpanding(false);
  auto* search = new QLineEdit;
  search->setPlaceholderText(Interface::Tr("搜尋"));
  search->setClearButtonEnabled(true);
  auto* list = new QListWidget;
  list->setSelectionMode(QAbstractItemView::NoSelection);
  auto* empty = DimLabel(Interface::Tr("沒有紀錄"));
  empty->setAlignment(Qt::AlignCenter);
  auto* pages = new QStackedWidget;
  pages->addWidget(list);
  pages->addWidget(empty);
  auto* deleteMatches = new QPushButton(Interface::Tr("刪除符合項目…"));
  auto* clear = new QPushButton(Interface::Tr("全部清除…"));
  auto* actions = new QHBoxLayout;
  actions->addWidget(deleteMatches);
  actions->addStretch();
  actions->addWidget(clear);
  auto* layout = new QVBoxLayout(dialog);
  layout->addWidget(tabs);
  layout->addWidget(search);
  layout->addWidget(pages, 1);
  layout->addLayout(actions);

  auto failed = [dialog] { QMessageBox::warning(dialog, Interface::Tr("學習紀錄"), Interface::Tr("無法刪除")); };
  auto showEmpty = [list, pages] { pages->setCurrentIndex(list->count() ? 0 : 1); };
  auto addRow = [list, showEmpty](const QString& title, const QString& subtitle, const char* tag, std::function<bool()> forget) {
    auto* row = new QWidget;
    auto* line = new QHBoxLayout(row);
    auto* text = new QVBoxLayout;
    auto* word = new QLabel(title);
    word->setTextFormat(Qt::PlainText);  // what was typed, not markup
    text->addWidget(word);
    text->addWidget(DimLabel(subtitle));
    line->addLayout(text, 1);
    if (tag) line->addWidget(DimLabel(Interface::Tr(tag)));
    auto* remove = new QToolButton;
    QIcon trash = QIcon::fromTheme("edit-delete");
    if (trash.isNull()) remove->setText(Interface::Tr("刪除"));  // a theme without it
    else remove->setIcon(trash);
    remove->setAutoRaise(true);
    remove->setToolTip(Interface::Tr("刪除"));
    remove->setAccessibleName(Interface::Tr("刪除"));
    line->addWidget(remove);
    auto* item = new QListWidgetItem(list);
    item->setSizeHint(row->sizeHint());
    list->setItemWidget(item, row);
    // Only the row goes, so the list keeps its scroll position.
    QObject::connect(remove, &QToolButton::clicked, list, [list, item, forget, showEmpty] {
      if (!forget()) return;
      delete list->takeItem(list->row(item));
      showEmpty();
    });
  };
  auto fill = [=] {
    QString query = search->text();
    list->clear();
    size_t matches = 0;
    if (tabs->currentIndex() == 0) {
      for (const auto& choice : state->choices) {
        if (!Matches(choice, query)) continue;
        matches++;
        addRow(QString::fromStdString(choice.word), ReadingText(choice.reading), choice.newWord ? "新詞" : nullptr, [=] {
          if (!LearningRecords::ForgetChoices(state->folder, {choice})) {
            failed();
            return false;
          }
          state->reload();
          return true;
        });
      }
    } else {
      for (const auto& typed : state->typed) {
        if (!Matches(typed, query) || matches++ >= kTypedListed) continue;
        addRow(QString::fromStdString(typed.text), TrArg("%s 次", typed.count), typed.start ? "句首" : typed.end ? "句尾" : nullptr, [=] {
          if (!LearningRecords::ForgetTyped(state->folder, {typed.triple})) {
            failed();
            return false;
          }
          state->reload();
          return true;
        });
      }
    }
    showEmpty();
    deleteMatches->setEnabled(!query.isEmpty() && matches > 0);
  };
  QObject::connect(search, &QLineEdit::textChanged, dialog, fill);
  QObject::connect(tabs, &QTabBar::currentChanged, dialog, fill);

  QObject::connect(deleteMatches, &QPushButton::clicked, dialog, [=] {
    QString query = search->text();
    std::vector<LearningRecords::Choice> choices;
    std::vector<std::string> triples;
    if (tabs->currentIndex() == 0) {
      std::copy_if(state->choices.begin(), state->choices.end(), std::back_inserter(choices), [&](const auto& c) { return Matches(c, query); });
    } else {
      for (const auto& typed : state->typed) {
        if (Matches(typed, query)) triples.push_back(typed.triple);
      }
    }
    QMessageBox question(QMessageBox::Warning, Interface::Tr("學習紀錄"), TrArg("刪除 %s 筆項目？", choices.size() + triples.size()),
                         QMessageBox::NoButton, dialog);
    question.setInformativeText(Interface::Tr("此操作無法復原。"));
    QPushButton* remove = question.addButton(Interface::Tr("刪除"), QMessageBox::DestructiveRole);
    question.setDefaultButton(question.addButton(Interface::Tr("取消"), QMessageBox::RejectRole));
    question.exec();
    if (question.clickedButton() != remove) return;
    bool forgotten = choices.empty() ? LearningRecords::ForgetTyped(state->folder, triples) : LearningRecords::ForgetChoices(state->folder, choices);
    if (!forgotten) failed();
    state->reload();
    fill();
  });
  QObject::connect(clear, &QPushButton::clicked, dialog, [=] {
    QMessageBox question(QMessageBox::Warning, Interface::Tr("學習紀錄"), Interface::Tr("清除所有學習紀錄？"), QMessageBox::NoButton, dialog);
    question.setInformativeText(Interface::Tr("此操作無法復原。"));
    QPushButton* confirm = question.addButton(Interface::Tr("清除"), QMessageBox::DestructiveRole);
    question.setDefaultButton(question.addButton(Interface::Tr("取消"), QMessageBox::RejectRole));
    question.exec();
    if (question.clickedButton() != confirm) return;
    if (!LearningRecords::Clear(state->folder)) failed();
    state->reload();
    fill();
  });
  fill();
  dialog->show();
}

// The search's results again, once the window shows other settings or another language.
void RefreshSearch(QWidget& window) {
  if (auto* search = window.findChild<QLineEdit*>("search")) emit search->textChanged(search->text());
}

void TranslateWindow(QWidget& window) {
  auto translate = [](QString text) {
    int start = text.indexOf("　");
    QString prefix = start == 1 ? text.left(2) : QString();
    QString suffix = text.endsWith("：") ? "：" : "";
    auto source = text.mid(prefix.size(), text.size()-prefix.size()-suffix.size()).toUtf8();
    return prefix + QString::fromUtf8(Interface::Tr(source.constData())) + suffix;
  };
  if (window.windowTitle() != "Project Key") window.setWindowTitle(Interface::Tr("Project Key 設定"));
  auto update = [&](auto* item) {
    if (!item->property("sourceText").isValid()) item->setProperty("sourceText", item->text());
    auto source = item->property("sourceText").toString();
    if (item->text() == source || item->property("translated").toBool()) {
      auto result = translate(source);
      if (result != source) item->setProperty("translated", true);
      if (result != item->text()) item->setText(result);
    }
  };
  for (auto* label : window.findChildren<QLabel*>()) if (!label->text().isEmpty()) update(label);
  for (auto* button : window.findChildren<QAbstractButton*>()) update(button);
  for (auto* box : window.findChildren<QComboBox*>()) {
    if (box->property("languagePicker").toBool()) continue;
    QSignalBlocker block(box);
    for (int i = 0; i < box->count(); ++i) {
      constexpr int sourceRole = Qt::UserRole + 24;
      if (!box->itemData(i, sourceRole).isValid()) box->setItemData(i, box->itemText(i), sourceRole);
      box->setItemText(i, translate(box->itemData(i, sourceRole).toString()));
    }
  }
  for (auto* list : window.findChildren<QListWidget*>()) {
    for (int i = 0; i < list->count(); ++i) {
      auto* item = list->item(i);
      if (!item->data(Qt::UserRole+1).isValid()) item->setData(Qt::UserRole+1,item->text());
      item->setText(translate(item->data(Qt::UserRole+1).toString()));
    }
  }
  if (auto* search = window.findChild<QLineEdit*>("search")) {
    search->setPlaceholderText(Interface::Tr("搜尋"));
    search->setAccessibleName(Interface::Tr("搜尋"));
    RefreshSearch(window);
  }
}

QComboBox* LanguageChoice(QWidget& window) {
  auto* choice = new QComboBox;
  choice->setProperty("languagePicker", true);
  choice->addItems({Interface::Tr("跟隨系統"), "繁體中文", "简体中文", "English", "日本語"});
  choice->setCurrentIndex(Interface::selection);
  auto refresh = [choice, &window] {
    QSignalBlocker block(choice);
    choice->setCurrentIndex(Interface::selection);
    choice->setItemText(0, Interface::Tr("跟隨系統"));
    TranslateWindow(window);
  };
  QObject::connect(choice, qOverload<int>(&QComboBox::currentIndexChanged), choice, [refresh](int i) {
    if (i < 0 || i == Interface::selection) return;
    Interface::Set(i);
    refresh();
    QDBusInterface(kFcitx, "/projectkey", "org.projectkey.Engine").asyncCall("RefreshLanguage");
  });
  auto* monitor = new QFileSystemWatcher(choice);
  monitor->addPath(QString::fromStdString(Interface::Directory().string()));
  QObject::connect(monitor, &QFileSystemWatcher::directoryChanged, choice, [refresh] {
    int current = Interface::Read();
    if (current == Interface::selection) return;
    Interface::selection = current;
    refresh();
  });
  return choice;
}

int Welcome(QApplication& app, QDBusInterface& controller) {
  qDBusRegisterMetaType<GroupEntry>();
  qDBusRegisterMetaType<QList<GroupEntry>>();
  QWidget window;
  window.setWindowTitle("Project Key");
  auto* layout = new QVBoxLayout(&window);
  layout->setContentsMargins(24, 22, 24, 22);
  layout->setSpacing(16);

  auto styleCard = [](QFrame* f) {
    f->setObjectName("pkCard");
    f->setStyleSheet("QFrame#pkCard { border: 1px solid rgba(128,128,128,0.28); border-radius: 10px; background: rgba(128,128,128,0.06); }");
  };
  const char* kChipCss =
      "QPushButton { padding: 5px 12px; border-radius: 7px; border: 1px solid rgba(128,128,128,0.32); background: rgba(128,128,128,0.05); }"
      "QPushButton:checked { border: 1.5px solid #1aa08b; background: rgba(20,128,111,0.18); }";

  const QVariantMap initial = ReadConfig(controller);
  WelcomeDirection dir = DirectionFromConfig([&](const char* k) {
    return Text(initial.value(k)).toStdString();
  });
  bool dirty = false;
  bool pendingWrite = false;
  auto flushConfig = [&] {
    if (!dirty && !pendingWrite) return;
    bool allOk = true;
    for (const auto& [k, v] : WelcomeConfigUpdates(dir)) {
      if (!WriteConfig(controller, QString::fromStdString(k), QString::fromStdString(v))) allOk = false;
    }
    pendingWrite = !allOk;
    if (allOk) dirty = false;
  };

  auto* header = new QHBoxLayout;
  auto* icon = new QLabel;
  icon->setPixmap(QIcon::fromTheme("fcitx-projectkey").pixmap(44, 44));
  header->addWidget(icon);
  auto* titleCol = new QVBoxLayout;
  titleCol->setSpacing(3);
  auto* title = new QLabel("Project Key");
  QFont titleFont = title->font();
  titleFont.setPointSizeF(titleFont.pointSizeF() * 1.5);
  titleFont.setBold(true);
  title->setFont(titleFont);
  titleCol->addWidget(title);
  auto* crumbRow = new QHBoxLayout;
  crumbRow->setSpacing(5);
  auto* crumbNum1 = new QLabel("1");
  crumbNum1->setAlignment(Qt::AlignCenter);
  crumbNum1->setFixedSize(18, 18);
  crumbNum1->setStyleSheet("border-radius: 9px; background: #14806f; color: white; font-size: 11px; font-weight: bold;");
  auto* crumbLbl1 = new QLabel("使用方向");
  auto* crumbSep = DimLabel("›");
  auto* crumbNum2 = new QLabel("2");
  crumbNum2->setAlignment(Qt::AlignCenter);
  crumbNum2->setFixedSize(18, 18);
  crumbNum2->setStyleSheet("border-radius: 9px; background: rgba(128,128,128,0.22); font-size: 11px; font-weight: bold;");
  auto* crumbLbl2 = DimLabel("啟用與試打");
  for (auto* w : {crumbNum1, crumbLbl1, crumbSep, crumbNum2, crumbLbl2}) crumbRow->addWidget(w);
  crumbRow->addStretch();
  titleCol->addLayout(crumbRow);
  header->addLayout(titleCol);
  header->addStretch();
  header->addWidget(LanguageChoice(window));
  layout->addLayout(header);

  auto* pages = new QStackedWidget;
  layout->addWidget(pages);

  // --- Step 1: Usage Direction ---
  auto* page1 = new QWidget;
  auto* p1Layout = new QVBoxLayout(page1);
  p1Layout->setContentsMargins(0, 0, 0, 0);
  p1Layout->setSpacing(12);

  auto* dirHead = new QHBoxLayout;
  auto* dirTitle = new QLabel("先選一個最接近的使用方向");
  QFont boldFont = dirTitle->font();
  boldFont.setBold(true);
  dirTitle->setFont(boldFont);
  dirHead->addWidget(dirTitle);
  dirHead->addStretch();
  dirHead->addWidget(DimLabel("之後隨時可在設定微調"));
  p1Layout->addLayout(dirHead);

  auto* presetGrid = new QGridLayout;
  presetGrid->setSpacing(10);
  QPushButton* presetBtns[4] = {};
  for (int i = 0; i < 4; ++i) {
    auto* btn = new QPushButton;
    btn->setCheckable(true);
    btn->setMinimumHeight(62);
    btn->setStyleSheet("QPushButton { text-align: left; padding: 0px; border-radius: 10px;"
                       "  border: 1.5px solid rgba(128,128,128,0.26); background: rgba(128,128,128,0.06); }"
                       "QPushButton:hover { border-color: rgba(128,128,128,0.45); }"
                       "QPushButton:checked { border: 1.5px solid #1aa08b; background: rgba(20, 128, 111, 0.18); }");
    auto* inner = new QHBoxLayout(btn);
    inner->setContentsMargins(12, 10, 12, 10);
    inner->setSpacing(12);
    auto* glyph = new QLabel(kWelcomePresets[i].glyph);
    glyph->setFixedSize(34, 34);
    glyph->setAlignment(Qt::AlignCenter);
    glyph->setStyleSheet("border-radius: 8px; background: rgba(128,128,128,0.16); font-weight: bold; font-size: 14px;");
    inner->addWidget(glyph);
    auto* meta = new QVBoxLayout;
    meta->setSpacing(2);
    auto* pTitle = new QLabel(kWelcomePresets[i].title);
    pTitle->setFont(boldFont);
    auto* pDesc = DimLabel(kWelcomePresets[i].detail);
    QFont descFont = pDesc->font();
    descFont.setPointSizeF(descFont.pointSizeF() * 0.88);
    pDesc->setFont(descFont);
    meta->addWidget(pTitle);
    meta->addWidget(pDesc);
    inner->addLayout(meta, 1);
    presetBtns[i] = btn;
    presetGrid->addWidget(btn, i / 2, i % 2);
  }
  p1Layout->addLayout(presetGrid);

  auto* fineBox = new QFrame;
  styleCard(fineBox);
  auto* fineOuter = new QVBoxLayout(fineBox);
  fineOuter->setContentsMargins(16, 14, 16, 14);
  fineOuter->setSpacing(12);

  // Two-line Input Languages block so long English labels never wrap or clip
  auto* langBlock = new QVBoxLayout;
  langBlock->setSpacing(8);
  langBlock->addWidget(new QLabel("輸入語言"));
  auto* langRow = new QHBoxLayout;
  langRow->setSpacing(6);
  auto* btnTrad = new QPushButton("繁體中文");
  auto* btnSimp = new QPushButton("簡體中文");
  auto* btnJa = new QPushButton("日文");
  for (auto* b : {btnTrad, btnSimp, btnJa}) {
    b->setCheckable(true);
    b->setStyleSheet(kChipCss);
  }
  auto* jaMode = new QComboBox;
  jaMode->addItems({"羅馬字", "注音", "JIS かな"});
  langRow->addWidget(btnTrad);
  langRow->addWidget(btnSimp);
  langRow->addWidget(btnJa);
  langRow->addWidget(jaMode);
  langRow->addStretch();
  langBlock->addLayout(langRow);
  fineOuter->addLayout(langBlock);

  auto* fineForm = new QFormLayout;
  fineForm->setHorizontalSpacing(14);
  fineForm->setVerticalSpacing(12);
  fineOuter->addLayout(fineForm);

  auto* methodRowWidget = new QWidget;
  auto* methodRow = new QHBoxLayout(methodRowWidget);
  methodRow->setContentsMargins(0, 0, 0, 0);
  methodRow->setSpacing(6);
  auto* familyCombo = new QComboBox;
  familyCombo->addItems({"注音", "拼音（Beta）", "雙拼"});
  auto* layoutCombo = new QComboBox;
  methodRow->addWidget(familyCombo);
  methodRow->addWidget(layoutCombo);
  methodRow->addStretch();
  auto* methodLabel = new QLabel("中文輸入方式：");
  fineForm->addRow(methodLabel, methodRowWidget);

  auto* styleRowWidget = new QWidget;
  auto* styleRow = new QHBoxLayout(styleRowWidget);
  styleRow->setContentsMargins(0, 0, 0, 0);
  styleRow->setSpacing(6);
  auto* btnSentence = new QPushButton("整句選字");
  auto* btnBoBan = new QPushButton("ㄅ半逐字");
  btnSentence->setCheckable(true);
  btnBoBan->setCheckable(true);
  btnSentence->setStyleSheet(kChipCss);
  btnBoBan->setStyleSheet(kChipCss);
  auto* zhGroup = new QButtonGroup(&window);
  zhGroup->addButton(btnSentence, 0);
  zhGroup->addButton(btnBoBan, 1);
  auto* chkDigit = new QCheckBox("數字鍵選字");
  auto* chkMixed = new QCheckBox("中英混打");
  styleRow->addWidget(btnSentence);
  styleRow->addWidget(btnBoBan);
  styleRow->addWidget(chkDigit);
  styleRow->addSpacing(6);
  styleRow->addWidget(chkMixed);
  styleRow->addStretch();
  auto* styleLabel = new QLabel("注音手感：");
  fineForm->addRow(styleLabel, styleRowWidget);

  auto* switchOptRow = new QHBoxLayout;
  switchOptRow->setSpacing(6);
  auto* switchCombo = new QComboBox;
  switchCombo->addItems({"單按 Shift 切換", "Caps Lock 切換", "Shift 與 Caps Lock"});
  auto* btnHoriz = new QPushButton("橫式");
  auto* btnVert = new QPushButton("直式");
  btnHoriz->setCheckable(true);
  btnVert->setCheckable(true);
  btnHoriz->setStyleSheet(kChipCss);
  btnVert->setStyleSheet(kChipCss);
  auto* oriGroup = new QButtonGroup(&window);
  oriGroup->addButton(btnHoriz, 0);
  oriGroup->addButton(btnVert, 1);
  switchOptRow->addWidget(switchCombo);
  switchOptRow->addWidget(btnHoriz);
  switchOptRow->addWidget(btnVert);
  switchOptRow->addStretch();
  fineForm->addRow("切換與候選列：", switchOptRow);
  p1Layout->addWidget(fineBox);

  auto* guardLabel = new QLabel;
  guardLabel->setStyleSheet("color: #c2511a;");
  guardLabel->setAlignment(Qt::AlignRight);
  guardLabel->setVisible(false);
  p1Layout->addWidget(guardLabel);

  p1Layout->addSpacing(4);
  auto* footer1 = new QHBoxLayout;
  auto* settings1 = new QPushButton("設定…");
  settings1->setFlat(true);
  footer1->addWidget(settings1);
  footer1->addStretch();
  auto* nextBtn = new QPushButton("套用並繼續");
  nextBtn->setDefault(true);
  footer1->addWidget(nextBtn);
  p1Layout->addLayout(footer1);

  // --- Step 2: Enable, Switch & Try Typing ---
  auto* page2 = new QWidget;
  auto* p2Layout = new QVBoxLayout(page2);
  p2Layout->setContentsMargins(0, 0, 0, 0);
  p2Layout->setSpacing(14);

  auto* steps = new QFrame;
  styleCard(steps);
  auto* grid = new QGridLayout(steps);
  grid->setContentsMargins(16, 14, 16, 14);
  grid->setHorizontalSpacing(12);
  grid->setVerticalSpacing(12);
  grid->setColumnStretch(2, 1);
  QLabel* marks[3];
  const char* titles[] = {"加入輸入法", "切換到 Project Key", "試打"};
  for (int row = 0; row < 3; row++) {
    marks[row] = new QLabel;
    marks[row]->setFixedWidth(20);
    marks[row]->setAlignment(Qt::AlignCenter);
    grid->addWidget(marks[row], row, 0);
    grid->addWidget(new QLabel(titles[row]), row, 1);
  }
  auto* add = new QPushButton("加入");
  add->setDefault(true);
  QLabel* added = DimLabel("已加入");
  auto* addCell = new QHBoxLayout;
  addCell->addWidget(add);
  addCell->addWidget(added);
  grid->addLayout(addCell, 0, 3, Qt::AlignRight);
  auto* shortcut = new QLabel("<span style=\"padding:2px 6px; border:1px solid rgba(128,128,128,0.45); border-radius:4px; background:rgba(128,128,128,0.16); font-weight:600;\">Ctrl</span> + <span style=\"padding:2px 6px; border:1px solid rgba(128,128,128,0.45); border-radius:4px; background:rgba(128,128,128,0.16); font-weight:600;\">Space</span>");
  QLabel* inUse = DimLabel("使用中");
  auto* switchCell = new QHBoxLayout;
  switchCell->addWidget(shortcut);
  switchCell->addWidget(inUse);
  grid->addLayout(switchCell, 1, 3, Qt::AlignRight);
  QLabel* hints = DimLabel("");
  hints->setWordWrap(true);
  grid->addWidget(hints, 3, 1, 1, 3);
  auto* text = new QPlainTextEdit;
  text->setFixedHeight(86);
  text->document()->setDocumentMargin(10);
  text->setStyleSheet("QPlainTextEdit { border: 1px solid rgba(128,128,128,0.36); border-radius: 8px; }");
  QFont textFont = text->font();
  textFont.setPointSizeF(textFont.pointSizeF() * 1.1);
  text->setFont(textFont);
  grid->addWidget(text, 4, 1, 1, 3);
  QLabel* summaryLabel = DimLabel("");
  grid->addWidget(summaryLabel, 5, 1, 1, 3);
  p2Layout->addWidget(steps);

  QNetworkAccessManager network;
  auto* modelsFrame = new QFrame;
  styleCard(modelsFrame);
  auto* modelsRow = new QHBoxLayout(modelsFrame);
  modelsRow->setContentsMargins(16, 12, 16, 12);
  modelsRow->addWidget(new QLabel("選字模型"));
  modelsRow->addStretch();
  auto* models = DimLabel(Interface::Label(InstalledModelsText()).c_str());
  modelsRow->addWidget(models);
  CheckForModels(network, models, nullptr, nullptr, true);
  p2Layout->addWidget(modelsFrame);

  p2Layout->addSpacing(4);
  auto* footer2 = new QHBoxLayout;
  auto* backBtn = new QPushButton("調整方向");
  backBtn->setFlat(true);
  footer2->addWidget(backBtn);
  auto* settings2 = new QPushButton("設定…");
  settings2->setFlat(true);
  footer2->addWidget(settings2);
  footer2->addStretch();
  auto* done = new QPushButton("稍後再試");
  footer2->addWidget(done);
  p2Layout->addLayout(footer2);

  pages->addWidget(page1);
  pages->addWidget(page2);

  bool syncing = false;
  auto updateHints = [&] {
    QStringList parts;
    for (const auto& h : WelcomeTryHints(dir)) {
      parts << QString("<span style=\"padding:2px 6px; border:1px solid rgba(128,128,128,0.45); border-radius:4px; background:rgba(128,128,128,0.16); font-weight:600;\">%1</span>&nbsp;%2")
                   .arg(QString::fromStdString(h.key).toHtmlEscaped(), QString::fromUtf8(Interface::Tr(h.label.c_str())).toHtmlEscaped());
    }
    hints->setText(parts.join("&nbsp;&nbsp;&nbsp;"));
    summaryLabel->setText(QString::fromStdString(WelcomeDirectionSummary(dir, Interface::Tr)));
  };

  auto syncUI = [&] {
    syncing = true;
    int preset = MatchWelcomePreset(dir);
    for (int i = 0; i < 4; ++i) presetBtns[i]->setChecked(i == preset);
    btnTrad->setChecked(dir.traditional);
    btnSimp->setChecked(dir.simplified);
    bool jaOn = dir.hasJapanese();
    btnJa->setChecked(jaOn);
    jaMode->setVisible(jaOn);
    if (jaOn) jaMode->setCurrentIndex(dir.japanese == "注音" ? 1 : (dir.japanese == "かな" ? 2 : 0));

    bool hasCh = dir.hasChinese();
    methodLabel->setVisible(hasCh);
    methodRowWidget->setVisible(hasCh);
    styleLabel->setVisible(hasCh);
    styleRowWidget->setVisible(hasCh);
    if (hasCh) {
      int fam = LayoutFamilyOf(dir.layout);
      familyCombo->setCurrentIndex(fam);
      const auto& layouts = LayoutsForFamily(fam);
      layoutCombo->clear();
      int sel = 0;
      constexpr int sourceRole = Qt::UserRole + 24;
      for (size_t i = 0; i < layouts.size(); ++i) {
        layoutCombo->addItem(Interface::Tr(layouts[i]));
        layoutCombo->setItemData(static_cast<int>(i), QString::fromUtf8(layouts[i]), sourceRole);
        if (dir.layout == layouts[i]) sel = static_cast<int>(i);
      }
      layoutCombo->setCurrentIndex(sel);
      bool isZh = dir.isZhuyin();
      const char* styleSrc = isZh ? "注音手感" : "拼音手感";
      styleLabel->setProperty("sourceText", QString::fromUtf8(styleSrc) + "：");
      styleLabel->setProperty("translated", true);
      styleLabel->setText(QString::fromUtf8(Interface::Tr(styleSrc)) + "：");
      btnSentence->setVisible(isZh);
      btnBoBan->setVisible(isZh);
      chkDigit->setVisible(!isZh);
      btnSentence->setChecked(!dir.boBan);
      btnBoBan->setChecked(dir.boBan);
      chkDigit->setChecked(dir.digitPicks);
      bool mixedDisabled = isZh && dir.boBan;
      chkMixed->setEnabled(!mixedDisabled);
      chkMixed->setChecked(!mixedDisabled && dir.mixedInput);
    }
    switchCombo->setCurrentIndex(dir.switchKey);
    btnHoriz->setChecked(!dir.vertical);
    btnVert->setChecked(dir.vertical);
    updateHints();
    syncing = false;
  };

  for (int i = 0; i < 4; ++i) {
    QObject::connect(presetBtns[i], &QPushButton::clicked, [&, i] {
      if (syncing) return;
      ApplyWelcomePreset(dir, i);
      dirty = true;
      guardLabel->clear();
      guardLabel->setVisible(false);
      syncUI();
    });
  }
  auto onLang = [&](QPushButton* clicked) {
    if (syncing) return;
    if (!btnTrad->isChecked() && !btnSimp->isChecked() && !btnJa->isChecked()) {
      syncing = true;
      clicked->setChecked(true);
      syncing = false;
      guardLabel->setText(Interface::Tr("至少保留一種輸入語言"));
      guardLabel->setVisible(true);
      return;
    }
    dir.traditional = btnTrad->isChecked();
    dir.simplified = btnSimp->isChecked();
    if (btnJa->isChecked() && !dir.hasJapanese()) dir.japanese = "羅馬字";
    if (!btnJa->isChecked()) dir.japanese = "關閉";
    dirty = true;
    guardLabel->clear();
    guardLabel->setVisible(false);
    syncUI();
  };
  QObject::connect(btnTrad, &QPushButton::clicked, [&] { onLang(btnTrad); });
  QObject::connect(btnSimp, &QPushButton::clicked, [&] { onLang(btnSimp); });
  QObject::connect(btnJa, &QPushButton::clicked, [&] { onLang(btnJa); });
  QObject::connect(jaMode, QOverload<int>::of(&QComboBox::currentIndexChanged), [&](int idx) {
    if (syncing || !dir.hasJapanese()) return;
    static const char* vals[] = {"羅馬字", "注音", "かな"};
    if (idx >= 0 && idx < 3) dir.japanese = vals[idx];
    dirty = true;
    syncUI();
  });
  QObject::connect(familyCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [&](int fam) {
    if (syncing) return;
    dir.layout = LayoutsForFamily(fam).front();
    if (fam != 0) dir.boBan = false;
    dirty = true;
    syncUI();
  });
  QObject::connect(layoutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [&](int idx) {
    if (syncing || idx < 0) return;
    const auto& layouts = LayoutsForFamily(familyCombo->currentIndex());
    if (static_cast<size_t>(idx) < layouts.size()) dir.layout = layouts[idx];
    dirty = true;
    syncUI();
  });
  QObject::connect(btnSentence, &QPushButton::clicked, [&] { if (!syncing) { dir.boBan = false; dirty = true; syncUI(); } });
  QObject::connect(btnBoBan, &QPushButton::clicked, [&] { if (!syncing) { dir.boBan = true; dirty = true; syncUI(); } });
  QObject::connect(chkDigit, &QCheckBox::toggled, [&](bool on) { if (!syncing) { dir.digitPicks = on; dirty = true; syncUI(); } });
  QObject::connect(chkMixed, &QCheckBox::toggled, [&](bool on) { if (!syncing) { dir.mixedInput = on; dirty = true; syncUI(); } });
  QObject::connect(switchCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), [&](int idx) {
    if (!syncing && idx >= 0) { dir.switchKey = idx; dirty = true; syncUI(); }
  });
  QObject::connect(btnHoriz, &QPushButton::clicked, [&] { if (!syncing) { dir.vertical = false; dirty = true; syncUI(); } });
  QObject::connect(btnVert, &QPushButton::clicked, [&] { if (!syncing) { dir.vertical = true; dirty = true; syncUI(); } });

  int step = -1;
  bool addFailed = false;
  auto refresh = [&] {
    if (pendingWrite) flushConfig();
    InputMethodGroup group = CurrentGroup(controller);
    bool isAdded = group.has(kInputMethod), tried = !text->toPlainText().isEmpty();
    QDBusReply<QString> current = controller.call("CurrentInputMethod");
    int now = WelcomeStep(isAdded, isAdded && current.isValid() && current.value() == kInputMethod, tried);
    added->setText(Interface::Tr(isAdded ? "已加入" : group.name.isEmpty() ? "Fcitx5 沒有執行" : "請重新啟動 Fcitx5"));
    added->setVisible(now > 0 || group.name.isEmpty() || addFailed);
    add->setVisible(now == 0 && !group.name.isEmpty() && !addFailed);
    if (now == step) return;
    step = now;
    for (int row = 0; row < 3; row++) {
      QColor color = step > row ? QColor(39, 174, 96) : step == row ? window.palette().color(QPalette::Highlight)
                                                                  : window.palette().color(QPalette::PlaceholderText);
      marks[row]->setText(QString("<span style=\"color:%1\">%2</span>").arg(color.name(), step > row ? "✓" : step == row ? "●" : "○"));
    }
    shortcut->setVisible(step <= 1);
    inUse->setVisible(step > 1);
    shortcut->setEnabled(step == 1);
    hints->setEnabled(step >= 1);
    text->setEnabled(step >= 1);
    done->setText(Interface::Tr(step >= 2 ? "完成" : "稍後再試"));
    done->setDefault(step >= 2);
    if (step == 2 && pages->currentIndex() == 1) text->setFocus();
  };

  QObject::connect(nextBtn, &QPushButton::clicked, [&] {
    flushConfig();
    updateHints();
    pages->setCurrentIndex(1);
    crumbNum1->setText("✓");
    crumbNum1->setStyleSheet("border-radius: 9px; background: #26a269; color: white; font-size: 11px; font-weight: bold;");
    crumbNum2->setStyleSheet("border-radius: 9px; background: #14806f; color: white; font-size: 11px; font-weight: bold;");
    if (step == 2) text->setFocus();
  });
  QObject::connect(backBtn, &QPushButton::clicked, [&] {
    pages->setCurrentIndex(0);
    crumbNum1->setText("1");
    crumbNum1->setStyleSheet("border-radius: 9px; background: #14806f; color: white; font-size: 11px; font-weight: bold;");
    crumbNum2->setStyleSheet("border-radius: 9px; background: rgba(128,128,128,0.22); font-size: 11px; font-weight: bold;");
  });
  QObject::connect(add, &QPushButton::clicked, [&] {
    InputMethodGroup group = CurrentGroup(controller);
    if (!group.name.isEmpty()) {
      group.entries.append(GroupEntry{kInputMethod, ""});
      controller.call("SetInputMethodGroupInfo", group.name, group.layout, QVariant::fromValue(group.entries));
    }
    addFailed = !CurrentGroup(controller).has(kInputMethod);
    flushConfig();
    refresh();
  });
  QObject::connect(text, &QPlainTextEdit::textChanged, refresh);
  QObject::connect(settings1, &QPushButton::clicked, [&app] { QProcess::startDetached(app.applicationFilePath(), {}); });
  QObject::connect(settings2, &QPushButton::clicked, [&app] { QProcess::startDetached(app.applicationFilePath(), {}); });
  QObject::connect(done, &QPushButton::clicked, &window, &QWidget::close);

  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, refresh);
  poll.start(500);
  syncUI();
  refresh();
  window.setMinimumWidth(600);
  TranslateWindow(window);
  window.adjustSize();
  window.show();
  int code = app.exec();
  WelcomeState st = ReadWelcomeState();
  st.lastSeenVersion = PROJECTKEY_VERSION;
  WriteWelcomeState(st);
  return code;
}

int WhatsNew(QApplication& app) {
  WelcomeState st = ReadWelcomeState();
  WhatsNewDigest digest = BuildWhatsNewDigest(LoadQtBundledChangelog(), st.lastSeenVersion, PROJECTKEY_VERSION, "Linux");

  QWidget window;
  window.setWindowTitle("Project Key");
  auto* layout = new QVBoxLayout(&window);
  layout->setContentsMargins(24, 22, 24, 22);
  layout->setSpacing(16);

  auto styleCard = [](QFrame* f) {
    f->setObjectName("pkCard");
    f->setStyleSheet("QFrame#pkCard { border: 1px solid rgba(128,128,128,0.28); border-radius: 10px; background: rgba(128,128,128,0.06); }");
  };
  const char* kChipCss =
      "QPushButton { padding: 5px 12px; border-radius: 7px; border: 1px solid rgba(128,128,128,0.32); background: rgba(128,128,128,0.05); }"
      "QPushButton:checked { border: 1.5px solid #1aa08b; background: rgba(20,128,111,0.18); }";

  auto* header = new QHBoxLayout;
  auto* icon = new QLabel;
  icon->setPixmap(QIcon::fromTheme("fcitx-projectkey").pixmap(44, 44));
  header->addWidget(icon);
  auto* titleCol = new QVBoxLayout;
  titleCol->setSpacing(3);
  auto* titleRow = new QHBoxLayout;
  auto* title = new QLabel(Interface::Tr("已更新至 Project Key"));
  QFont tf = title->font();
  tf.setPointSizeF(tf.pointSizeF() * 1.35);
  tf.setBold(true);
  title->setFont(tf);
  titleRow->addWidget(title);
  std::string badgeStr = digest.versionBadge.empty() ? ("v" + std::string(PROJECTKEY_VERSION)) : digest.versionBadge;
  auto* badge = new QLabel(QString::fromStdString(badgeStr));
  badge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
  badge->setStyleSheet("padding: 2px 9px; border-radius: 9px; background: rgba(20,128,111,0.20); color: #2bc4ab; font-weight: 600;");
  titleRow->addWidget(badge);
  titleRow->addStretch();
  titleCol->addLayout(titleRow);
  std::string subStr;
  if (digest.releaseCount > 1) subStr = Interface::Format("涵蓋 %s 個版本更新", std::to_string(digest.releaseCount));
  else if (!digest.fromVersion.empty()) subStr = Interface::Format("從 %s 升級", digest.fromVersion);
  if (!digest.date.empty()) subStr += (subStr.empty() ? "" : " · ") + digest.date;
  if (!subStr.empty()) titleCol->addWidget(DimLabel(subStr.c_str()));
  header->addLayout(titleCol);
  layout->addLayout(header);

  if (!digest.summary.empty()) {
    auto* sum = new QLabel(QString::fromStdString(digest.summary));
    sum->setWordWrap(true);
    layout->addWidget(sum);
  }

  auto* hlFrame = new QFrame;
  hlFrame->setObjectName("pkCard");
  hlFrame->setStyleSheet("QFrame#pkCard { border: 1px solid rgba(128,128,128,0.28); border-radius: 10px; background: rgba(128,128,128,0.06); }");
  auto* hlBox = new QVBoxLayout(hlFrame);
  hlBox->setContentsMargins(16, 14, 16, 14);
  hlBox->setSpacing(10);
  if (digest.highlights.empty()) {
    hlBox->addWidget(new QLabel(Interface::Tr("本次更新沒有可顯示的摘要。")));
  } else {
    for (size_t i = 0; i < digest.highlights.size(); ++i) {
      if (i > 0) {
        auto* sep = new QFrame;
        sep->setFrameShape(QFrame::HLine);
        sep->setStyleSheet("color: rgba(128,128,128,0.22);");
        hlBox->addWidget(sep);
      }
      const auto& h = digest.highlights[i];
      auto* itemTitle = new QLabel(QString::fromStdString(h.title));
      QFont bf = itemTitle->font();
      bf.setBold(true);
      itemTitle->setFont(bf);
      itemTitle->setWordWrap(true);
      hlBox->addWidget(itemTitle);
      if (!h.detail.empty()) {
        auto* detail = DimLabel(h.detail.c_str());
        detail->setWordWrap(true);
        hlBox->addWidget(detail);
      }
    }
  }
  layout->addWidget(hlFrame);

  if (digest.totalItemCount > 0) {
    std::string countStr = digest.localItemCount < digest.totalItemCount
        ? Interface::Format("本機 %s 項 · 共 %s 項", std::to_string(digest.localItemCount), std::to_string(digest.totalItemCount))
        : Interface::Format("%s 項", std::to_string(digest.totalItemCount));
    auto* toggle = new QToolButton;
    toggle->setText(QString(" %1  ·  %2").arg(Interface::Tr("查看完整修正與改進"), QString::fromStdString(countStr)));
    toggle->setCheckable(true);
    toggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setArrowType(Qt::RightArrow);
    toggle->setStyleSheet("QToolButton { padding: 10px 14px; border-radius: 10px; border: 1px solid rgba(128,128,128,0.28); background: rgba(128,128,128,0.06); text-align: left; }");
    layout->addWidget(toggle);

    auto* drawer = new QWidget;
    drawer->setVisible(false);
    auto* dLayout = new QVBoxLayout(drawer);
    dLayout->setContentsMargins(0, 4, 0, 0);
    auto* bar = new QHBoxLayout;
    auto* btnLocal = new QPushButton(QString("%1 %2").arg(Interface::Tr("共通與本機")).arg(digest.localItemCount));
    auto* btnAll = new QPushButton(QString("%1 %2").arg(Interface::Tr("全部平台")).arg(digest.totalItemCount));
    btnLocal->setCheckable(true);
    btnAll->setCheckable(true);
    btnLocal->setChecked(true);
    auto* grp = new QButtonGroup(&window);
    grp->addButton(btnLocal, 0);
    grp->addButton(btnAll, 1);
    bar->addWidget(btnLocal);
    bar->addWidget(btnAll);
    bar->addStretch();
    if (!digest.url.empty() && digest.url.rfind("https://", 0) == 0) {
      auto* gh = new QLabel(QString("<a href=\"%1\">%2</a>").arg(QString::fromStdString(digest.url).toHtmlEscaped(), Interface::Tr("在 GitHub 查看完整發行說明")));
      gh->setOpenExternalLinks(true);
      bar->addWidget(gh);
    }
    dLayout->addLayout(bar);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setMaximumHeight(220);
    auto* listHost = new QWidget;
    auto* listBox = new QVBoxLayout(listHost);
    listBox->setSpacing(6);
    scroll->setWidget(listHost);
    dLayout->addWidget(scroll);
    layout->addWidget(drawer);

    auto populate = [&](bool localOnly) {
      ClearLayout(listBox);
      for (const auto& sec : digest.sections) {
        std::vector<const WhatsNewEntry*> shown;
        for (const auto& item : sec.items) if (!localOnly || item.local) shown.push_back(&item);
        if (shown.empty()) continue;
        auto* sh = new QLabel(QString::fromStdString(sec.title));
        QFont bf = sh->font();
        bf.setBold(true);
        sh->setFont(bf);
        listBox->addWidget(sh);
        for (const auto* item : shown) {
          std::string line = "• " + item->title + (item->detail.empty() ? "" : ("：" + item->detail));
          auto* lbl = new QLabel(QString::fromStdString(line));
          lbl->setWordWrap(true);
          listBox->addWidget(lbl);
        }
      }
      listBox->addStretch();
    };
    populate(true);
    QObject::connect(btnLocal, &QPushButton::clicked, [&] { populate(true); });
    QObject::connect(btnAll, &QPushButton::clicked, [&] { populate(false); });
    QObject::connect(toggle, &QToolButton::toggled, [&](bool open) {
      toggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
      drawer->setVisible(open);
      window.adjustSize();
    });
  }

  layout->addSpacing(4);
  auto* footer = new QHBoxLayout;
  auto* chkAuto = new QCheckBox(Interface::Tr("更新後自動顯示"));
  chkAuto->setChecked(st.showWhatsNewOnUpdate);
  footer->addWidget(chkAuto);
  footer->addStretch();
  auto* settings = new QPushButton(Interface::Tr("偏好設定…"));
  settings->setFlat(true);
  footer->addWidget(settings);
  auto* ok = new QPushButton(Interface::Tr("知道了"));
  ok->setDefault(true);
  footer->addWidget(ok);
  layout->addLayout(footer);

  QObject::connect(settings, &QPushButton::clicked, [&app] { QProcess::startDetached(app.applicationFilePath(), {}); });
  QObject::connect(ok, &QPushButton::clicked, &window, &QWidget::close);

  window.setFixedWidth(560);
  window.show();
  int code = app.exec();
  WelcomeState next = ReadWelcomeState();
  next.lastSeenVersion = PROJECTKEY_VERSION;
  next.showWhatsNewOnUpdate = chkAuto->isChecked();
  WriteWelcomeState(next);
  return code;
}

// Keep the two input forms readable on small displays and with large fonts.
class InputColumns : public QWidget {
 public:
  QBoxLayout* columns = new QBoxLayout(QBoxLayout::LeftToRight, this);
 protected:
  void resizeEvent(QResizeEvent* event) override {
    QWidget::resizeEvent(event);
    columns->setDirection(width() < 650 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  }
};

// The settings the search finds, and FindSettings's list of them.
struct SearchedSettings {
  struct Setting {
    QString title;
    int page;
    QWidget* control;
  };
  std::vector<Setting> settings;
  std::string lines;
};

// What the pages' forms have, once they are filled and before TranslateWindow changes their text.
SearchedSettings ListSettings(const std::vector<QScrollArea*>& pages, const std::vector<const char*>& pageTitles) {
  std::vector<SearchedSettings::Setting> settings;
  std::vector<std::vector<std::string>> lines;
  for (size_t page = 0; page < pages.size(); page++) {
    for (auto* form : pages[page]->widget()->findChildren<QFormLayout*>()) {
      QString group;
      for (int i = 0; i < form->rowCount(); i++) {
        auto* name = form->itemAt(i, QFormLayout::LabelRole);
        auto* field = form->itemAt(i, QFormLayout::FieldRole);
        if (!field) field = form->itemAt(i, QFormLayout::SpanningRole);
        if (!field) continue;
        // 繁體中文 and 簡體中文 are a line of their switch and its layouts.
        QWidget* control = field->layout() && field->layout()->count() ? field->layout()->itemAt(0)->widget() : field->widget();
        auto* label = name ? qobject_cast<QLabel*>(name->widget()) : nullptr;
        auto* text = qobject_cast<QLabel*>(control);
        if (!label && text) {
          if (text->font().bold()) group = text->text();                  // a heading
          else if (!lines.empty()) lines.back().push_back(text->text().toStdString());  // the note under a setting
          continue;
        }
        auto* button = qobject_cast<QAbstractButton*>(control);
        if (!label && (!button || (field->layout() && !qobject_cast<QCheckBox*>(button)))) continue;
        QString title = label ? label->text() : button->text();
        if (title.endsWith("：")) title.chop(1);
        std::vector<std::string> line = {title.toStdString(), pageTitles[page], group.toStdString()};
        if (auto* choice = qobject_cast<QComboBox*>(control)) {
          for (int option = 0; option < choice->count(); option++) line.push_back(choice->itemText(option).toStdString());
        }
        if (QVariant more = control->property("searchOptions"); more.isValid()) line.push_back(more.toString().toStdString());
        lines.push_back(line);
        settings.push_back({title, static_cast<int>(page), control});
      }
    }
  }
  std::string list;
  for (const auto& line : lines) list += ProjectKey::SettingLine(line);
  return {settings, list};
}

// Goes to a setting's page and marks the setting there for a moment.
void OpenSetting(QListWidget* sidebar, const std::vector<QScrollArea*>& pages, const SearchedSettings::Setting& setting) {
  for (int i = 0; i < sidebar->count(); i++) {
    QVariant page = sidebar->item(i)->data(Qt::UserRole);
    if (page.isValid() && page.toInt() == setting.page) sidebar->setCurrentRow(i);
  }
  // Once the page is laid out.
  QTimer::singleShot(0, setting.control, [scroll = pages[setting.page], control = setting.control] {
    scroll->ensureWidgetVisible(control, 0, scroll->height() / 3);
    control->setFocus(Qt::TabFocusReason);
    // Not every style shows the focus, and a disabled control takes none.
    auto* mark = new QRubberBand(QRubberBand::Rectangle, control->parentWidget());
    mark->setGeometry(control->geometry().adjusted(-3, -3, 3, 3));
    mark->show();
    QTimer::singleShot(1500, mark, &QObject::deleteLater);
  });
}

// The search over the sidebar, whose results stand in for the pages while it has text.
void AddSearch(QVBoxLayout* side, QListWidget* sidebar, const std::vector<QScrollArea*>& pages, const std::vector<const char*>& pageTitles) {
  const SearchedSettings searched = ListSettings(pages, pageTitles);
  auto* search = new QLineEdit;
  search->setObjectName("search");
  search->setClearButtonEnabled(true);
  auto* results = new QListWidget;
  results->setWordWrap(true);
  results->hide();
  auto* none = DimLabel("沒有符合的設定");
  none->setAlignment(Qt::AlignCenter);
  none->hide();
  side->insertWidget(0, search);
  side->addWidget(results, 1);
  side->addWidget(none, 1);
  QObject::connect(search, &QLineEdit::textChanged, results, [=](const QString& query) {
    results->clear();
    for (size_t found : ProjectKey::FindSettings(query.toStdString(), searched.lines)) {
      const SearchedSettings::Setting& setting = searched.settings[found];
      if (setting.control->isHidden()) continue;  // it applies only with another setting on
      auto* item = new QListWidgetItem(
          QString("%1\n%2").arg(Interface::Tr(setting.title.toUtf8().constData()), Interface::Tr(pageTitles[setting.page])), results);
      item->setData(Qt::UserRole, static_cast<int>(found));
    }
    bool searching = !query.trimmed().isEmpty();
    sidebar->setVisible(!searching);
    results->setVisible(searching && results->count());
    none->setVisible(searching && !results->count());
  });
  auto open = [=](QListWidgetItem* item) {
    OpenSetting(sidebar, pages, searched.settings[item->data(Qt::UserRole).toInt()]);
  };
  QObject::connect(results, &QListWidget::itemClicked, open);
  QObject::connect(results, &QListWidget::itemActivated, open);
  QObject::connect(search, &QLineEdit::returnPressed, results, [=] {
    if (results->count()) open(results->item(0));
  });
}

}  // namespace

static void EditWords(QWidget* parent, const std::string& name) {
  using namespace ProjectKey::LearningFile;
  const auto folder = UserData();
  const auto path = (folder / name).string();
  std::string original;
  const auto title = QString::fromUtf8(Interface::Tr(PhraseTitle(name)));
  if (folder.empty() || !Read(path, original, true, Format::Phrases)) {
    QMessageBox::warning(parent, title, Interface::Tr(lastFailure ? lastFailure : kReadError));
    return;
  }
  QDialog dialog(parent);
  dialog.setWindowTitle(title);
  dialog.resize(640, 450);
  auto* layout = new QVBoxLayout(&dialog);
  auto* editor = new QPlainTextEdit(QString::fromStdString(original.empty() ? PhraseTemplate(name) : original));
  layout->addWidget(editor);
  auto* buttons = new QHBoxLayout;
  buttons->addStretch();
  auto* cancel = new QPushButton(Interface::Tr("取消"));
  auto* save = new QPushButton(Interface::Tr("儲存"));
  buttons->addWidget(cancel);
  buttons->addWidget(save);
  layout->addLayout(buttons);
  QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
  QObject::connect(save, &QPushButton::clicked, [&] {
    if (UpdatePhrases(path, original, editor->toPlainText().toStdString())) dialog.accept();
    else QMessageBox::warning(&dialog, title, Interface::Tr(lastFailure));
  });
  dialog.exec();
}

int main(int argc, char** argv) {
  ProjectKey::EnableStorage();
  QApplication app(argc, argv);
  if (argc == 3 && std::string_view(argv[1]) == "--edit" && PhraseTitle(argv[2])) {
    EditWords(nullptr, argv[2]);
    return 0;
  }
  // Also the class in the window's WM_CLASS, by which GNOME on X11 matches it to projectkey-settings.desktop
  // (its name and icon); that property is Latin-1, so a Han name showed garbled there.
  QApplication::setApplicationName("projectkey-settings");
  QApplication::setDesktopFileName("projectkey-settings");
  QApplication::setWindowIcon(QIcon::fromTheme("fcitx-projectkey"));

  QDBusInterface controller(kFcitx, "/controller", "org.fcitx.Fcitx.Controller1");
  if (app.arguments().contains("--whats-new-auto")) {
    return ShouldShowWhatsNew(ReadWelcomeState(), PROJECTKEY_VERSION, true) ? WhatsNew(app) : 0;
  }
  if (app.arguments().contains("--whats-new")) return WhatsNew(app);
  if (app.arguments().contains("--welcome")) return Welcome(app, controller);
  const QVariantMap config = ReadConfig(controller);
  const bool available = !config.isEmpty();

  // A page for each section, listed in a sidebar as the other platforms' windows list them.
  QWidget window;
  window.setWindowTitle("Project Key 設定");
  auto* layout = new QVBoxLayout(&window);
  if (!available) {
    auto* message = new QLabel("讀不到設定：Fcitx5 沒有在執行，或沒有安裝 Project Key。");
    message->setWordWrap(true);
    layout->addWidget(message);
  }
  auto* split = new QHBoxLayout;
  layout->addLayout(split);
  auto* sidebar = new QListWidget;
  sidebar->setIconSize(QSize(16, 16));
  auto* sidePane = new QWidget;
  sidePane->setFixedWidth(180);
  auto* side = new QVBoxLayout(sidePane);
  side->setContentsMargins(0, 0, 0, 0);
  side->addWidget(sidebar, 1);
  split->addWidget(sidePane);
  auto* stack = new QStackedWidget;
  split->addWidget(stack);
  std::vector<QScrollArea*> pages;
  std::vector<const char*> pageTitles;
  auto page = [sidebar, stack, &pages, &pageTitles](const char* title, const char* icon, const char* category) {
    if (category) {
      auto* heading = new QListWidgetItem(category, sidebar);
      heading->setFlags(Qt::NoItemFlags);
      QFont font = sidebar->font();
      font.setBold(true);
      heading->setFont(font);
    }
    QString name = QString::fromUtf8(icon);
    auto* item = new QListWidgetItem(name.size() == 1 ? name + "　" + title : QString(title), sidebar);
    if (name.size() > 1) item->setIcon(QIcon::fromTheme(name, QIcon::fromTheme(name.section("-symbolic", 0, 0))));
    item->setData(Qt::UserRole, stack->count());
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget;
    auto* column = new QVBoxLayout(content);
    column->setAlignment(Qt::AlignTop);
    scroll->setWidget(content);
    stack->addWidget(scroll);
    pages.push_back(scroll);
    pageTitles.push_back(title);
    return column;
  };
  QObject::connect(sidebar, &QListWidget::currentItemChanged, [stack](QListWidgetItem* item) {
    if (item) stack->setCurrentIndex(item->data(Qt::UserRole).toInt());
  });
  // A form on each page, as KDE's own settings pages lay theirs out: labels ending in 「：」 to
  // the left of their controls and check boxes in the controls' column.
  auto newForm = [](QVBoxLayout* column) {
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    column->addLayout(form);
    return form;
  };
  auto label = [](const char* title) { return QString(title) + "："; };
  auto bold = [](const char* title) {
    auto* heading = new QLabel(title);
    QFont font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    return heading;
  };
  auto note = DimLabel;
  // Each setting's control shows the config again, after 恢復原廠設定.
  std::vector<std::function<void(const QVariantMap&)>> showConfig;
  QNetworkAccessManager network;
  QFormLayout* form = nullptr;
  QFormLayout* about = nullptr;
  std::map<QString, QCheckBox*> toggles;  // by key
  // The rows RowEnabled may grey out, field and label alike, looked at again after every change.
  struct GatedRow {
    QFormLayout* form;
    const Row* row;
    QWidget* field;
    QWidget* detail = nullptr;
  };
  std::vector<GatedRow> gated;
  auto refreshEnabled = [&gated, &window, available](const QVariantMap& config) {
    auto value = [&config](const std::string& key) { return Text(config.value(QString::fromStdString(key))).toStdString(); };
    for (const GatedRow& each : gated) {
      bool on = RowEnabled(*each.row, value);
      each.field->setEnabled(available && on);
      QWidget* label = each.form->labelForField(each.field);
      if (each.row->kind == Row::kToggle || each.row->kind == Row::kChoice) {
        bool visible = ShowRow(*each.row, value);
        each.field->setVisible(visible);
        if (each.detail) each.detail->setVisible(visible);
        if (label) label->setVisible(visible);
      }
      if (each.detail && each.row->key && strcmp(each.row->key, "ZhuyinToEnglish") == 0) {
        if (const char* detail = RowDetail(*each.row, value)) {
          if (auto* noteLabel = qobject_cast<QLabel*>(each.detail)) {
            QString source = QString::fromUtf8(detail);
            QString translated = QString::fromUtf8(Interface::Tr(detail));
            noteLabel->setProperty("sourceText", source);
            noteLabel->setProperty("translated", translated != source);
            noteLabel->setText(translated);
          }
        }
      }
      if (label) label->setEnabled(on);
    }
    RefreshSearch(window);
  };
  auto refreshSaved = [&controller, &refreshEnabled] {
    QVariantMap saved = ReadConfig(controller);
    if (!saved.isEmpty()) refreshEnabled(saved);
  };
  auto addToggle = [&](QFormLayout* target, const Row& row, bool inlineControl = false) {
    QString key = row.key;
    auto* box = new QCheckBox(row.title);
    box->setChecked(Text(config.value(key)) == "True");
    box->setEnabled(available);
    QObject::connect(box, &QCheckBox::toggled, [&controller, key, box](bool on) {
      bool refused = TurnsOffLastLanguage(key.toStdString(), on ? "True" : "False", [&controller](const std::string& other) {
        return Text(ReadConfig(controller).value(QString::fromStdString(other))).toStdString();
      });
      if (!refused && WriteConfig(controller, key, on ? "True" : "False")) return;
      QSignalBlocker quiet(box);
      box->setChecked(!on);
      if (!refused) Unsaved(box);
    });
    QObject::connect(box, &QCheckBox::toggled, refreshSaved);  // once saved, above
    showConfig.push_back([box, key](const QVariantMap& config) {
      QSignalBlocker quiet(box);
      box->setChecked(Text(config.value(key)) == "True");
    });
    if (!inlineControl) target->addRow(QString(), box);
    toggles[key] = box;
  };
  // A row enabled only while the toggle it is enabled with is on: its field and label alike.
  auto enableWith = [&](QFormLayout* target, const Row& row, QWidget* field) { gated.push_back({target, &row, field}); };
  QVBoxLayout* updatesColumn = nullptr;
  for (const Group& section : Groups()) {
    QVBoxLayout* pageColumn = nullptr;
    InputColumns* pair = nullptr;
    QCheckBox* language = nullptr;
    if (section.rows.front().kind == Row::kRestore) {
      // Updates page sits right above 關於 in the final sidebar run.
      updatesColumn = page("更新", "software-update-available", "系統");
      // 重設 goes under 關於, below a line and a bold heading.
      QVBoxLayout* column = page("關於", section.icon, nullptr);
      about = newForm(column);
      auto* line = new QFrame;
      line->setFrameShape(QFrame::HLine);
      line->setFrameShadow(QFrame::Sunken);
      column->addWidget(line);
      form = newForm(column);
      form->addRow(bold(section.title));
    } else {
      pageColumn = page(section.title, section.icon, section.category);
      form = newForm(pageColumn);
    }
    if (QString(section.title) == "一般設定") form->addRow("介面語言", LanguageChoice(window));
    QComboBox* shape = nullptr;
    QComboBox* legends = nullptr;
    for (const Row& listed : section.rows) {
#ifdef PROJECTKEY_ADVANCED_MODEL
      const Row& row = listed.kind == Row::kMicrophone
                           ? MicrophoneChoice(listed, ProjectKey::Microphone::Names(), Text(config.value(listed.key)).toStdString())
                           : listed;
#else
      const Row& row = listed;
#endif
      QString key = row.key;
      if (row.kind == Row::kHeading) {
        if (row.section == Row::Section::Zhuyin || row.section == Row::Section::Pinyin) {
          if (!pair) {
            pair = new InputColumns;
            pageColumn->addWidget(pair);
          }
          auto* column = new QVBoxLayout;
          pair->columns->addLayout(column, 1);
          form = newForm(column);
          form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        } else if (row.section == Row::Section::Shared) {
          form = newForm(pageColumn);
        }
        // One form keeps the page's controls in one column: the heading is a row of it, a line's
        // height below the rows before it.
        QLabel* heading = bold(row.title);
        if (form->rowCount() > 0) heading->setContentsMargins(0, heading->fontMetrics().height(), 0, 0);
        form->addRow(heading);
      } else if (row.kind == Row::kToggle) {
        bool keyboard = key == "TraditionalChinese" || key == "Simplified";
        addToggle(form, row, keyboard);
        if (keyboard) {
          language = toggles.at(key);
          if (row.detail) language->setToolTip(row.detail);
          enableWith(form, row, language);
          continue;
        }
        enableWith(form, row, toggles.at(key));
      } else if (row.kind == Row::kChoice) {
        QStringList values, shown;
        for (const char* value : row.values) values << value;
        for (const char* text : row.shown.empty() ? row.values : row.shown) shown << text;
        auto* combo = new QComboBox;
        if (key == "StatsShape") shape = combo;
        if (key == "StatsLegends") legends = combo;
        combo->addItems(shown);
        // The index last saved, which a refused change goes back to.
        auto show = [combo, key, values](const QVariantMap& config) {
          int index = std::max(0, static_cast<int>(values.indexOf(Text(config.value(key)))));
          QSignalBlocker quiet(combo);
          combo->setCurrentIndex(index);
          combo->setProperty("saved", index);
        };
        show(config);
        showConfig.push_back(show);
        combo->setEnabled(available);
        // qOverload: Qt 5 also has a QString overload of the signal.
        QObject::connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), [&controller, key, values, combo](int index) {
          if (index < 0) return;
          bool refused = TurnsOffLastLanguage(key.toStdString(), values[index].toStdString(), [&controller](const std::string& other) {
            return Text(ReadConfig(controller).value(QString::fromStdString(other))).toStdString();
          });
          if (!refused && WriteConfig(controller, key, values[index])) {
            combo->setProperty("saved", index);
            return;
          }
          QSignalBlocker quiet(combo);
          combo->setCurrentIndex(combo->property("saved").toInt());
          if (!refused) Unsaved(combo);
        });
        QObject::connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), refreshSaved);
        form->addRow(label(row.title), combo);
        enableWith(form, row, combo);
      } else if (row.kind == Row::kInputMethod) {
        const std::vector<InputMethod>& methods = *row.methods;  // Groups()'s, which outlive the window
        auto* method = new QComboBox;
        for (const InputMethod& choice : methods) method->addItem(choice.name);
        auto* layout = new QComboBox;
        auto* line = new QHBoxLayout;
        line->addWidget(language);
        line->addWidget(method);
        line->addWidget(layout);
        form->addRow(line);
        language->setProperty("searchOptions", QString::fromStdString(LayoutNames(row)));
        method->setAccessibleName(row.title);
        auto show = [&methods, method, layout, language](size_t chosen, size_t selected) {
          const InputMethod& shown = methods[chosen];
          QSignalBlocker quietMethod(method), quietLayout(layout);
          method->setCurrentIndex(static_cast<int>(chosen));
          method->setProperty("saved", static_cast<int>(chosen));
          layout->clear();
          for (const char* name : shown.shown.empty() ? shown.values : shown.shown) {
            layout->addItem(Interface::Tr(name));
            layout->setItemData(layout->count() - 1, name, Qt::UserRole + 24);
          }
          layout->setCurrentIndex(static_cast<int>(selected));
          layout->setProperty("saved", static_cast<int>(selected));
          layout->setAccessibleName(shown.layoutsTitle);
          method->setVisible(language->isChecked());
          layout->setVisible(language->isChecked() && shown.values.size() > 1);
        };
        QObject::connect(language, &QCheckBox::toggled, method, [language, method, layout] {
          method->setVisible(language->isChecked());
          layout->setVisible(language->isChecked() && layout->count() > 1);
        });
        auto showSaved = [&methods, key, show](const QVariantMap& config) {
          auto [chosen, selected] = FindLayout(methods, Text(config.value(key)).toStdString());
          show(chosen, selected);
        };
        showSaved(config);
        showConfig.push_back(showSaved);
        method->setEnabled(available);
        layout->setEnabled(available);
        // Another method saves its first layout.
        QObject::connect(method, qOverload<int>(&QComboBox::currentIndexChanged), [&controller, key, &methods, method, show](int index) {
          if (index < 0) return;
          if (WriteConfig(controller, key, methods[index].values.front())) return show(index, 0);
          QSignalBlocker quiet(method);
          method->setCurrentIndex(method->property("saved").toInt());
          Unsaved(method);
        });
        QObject::connect(layout, qOverload<int>(&QComboBox::currentIndexChanged), [&controller, key, &methods, method, layout](int index) {
          if (index < 0) return;
          if (WriteConfig(controller, key, methods[method->currentIndex()].values[index])) {
            layout->setProperty("saved", index);
            return;
          }
          QSignalBlocker quiet(layout);
          layout->setCurrentIndex(layout->property("saved").toInt());
          Unsaved(layout);
        });
        QObject::connect(method, qOverload<int>(&QComboBox::currentIndexChanged), refreshSaved);
        enableWith(form, row, method);
        enableWith(form, row, layout);
      } else if (row.kind == Row::kSelectionKeys) {
        // 自訂選字鍵: saved once they can pick; until then the note under it says what is wrong.
        auto* field = new QLineEdit;
        auto* error = new QLabel;
        QPalette palette = error->palette();
        palette.setColor(QPalette::WindowText, Qt::red);
        error->setPalette(palette);
        field->setMaxLength(9);
        field->setPlaceholderText("asdfghjkl");
        auto check = [&controller, field, error, key](const QString& text) {
          std::string keys = text.toStdString(), problem = keys.empty() ? "" : SelectionKeysError(keys);
          error->setText(QString::fromStdString(problem));
          error->setVisible(!problem.empty());
          if (!keys.empty() && problem.empty() && !WriteConfig(controller, key, text)) Unsaved(field);
        };
        auto show = [field, error, key](const QVariantMap& config) {
          QSignalBlocker quiet(field);
          field->setText(Text(config.value(key)));
          error->hide();
        };
        show(config);
        showConfig.push_back(show);
        field->setEnabled(available);
        QObject::connect(field, &QLineEdit::textEdited, check);
        form->addRow(label(row.title), field);
        form->addRow(QString(), error);
        error->hide();
        enableWith(form, row, field);
      } else if (row.kind == Row::kThemeColor) {
        auto* field = new ThemeColorField(controller, row);
        field->setProperty("searchOptions", QString::fromStdString(OptionNames(row)));
        field->show(config);
        field->setEnabled(available);
        showConfig.push_back([field](const QVariantMap& config) { field->show(config); });
        form->addRow(label(row.title), field);
      } else if (row.kind == Row::kKey || row.kind == Row::kShortcut) {
        auto* button = new KeyButton(controller, key, row.kind == Row::kShortcut);
        button->show(Text(config.value(key)));
        button->setEnabled(available);
        showConfig.push_back([button, key](const QVariantMap& config) { button->show(Text(config.value(key))); });
        form->addRow(label(row.title), button);
        enableWith(form, row, button);
      } else if (row.kind == Row::kEditPhrases) {
        auto* edit = new QPushButton("編輯…");
        QObject::connect(edit, &QPushButton::clicked, [edit, name = std::string(row.key)] {
          EditWords(edit->window(), name);
        });
        form->addRow(label(row.title), edit);
#ifdef PROJECTKEY_ADVANCED_MODEL
      } else if (row.kind == Row::kSpeechModel) {
        form->addRow(label(row.title), AddOnRow(network, SpeechAddOn(row.key), refreshSaved));
#endif
      } else if (row.kind == Row::kStats) {
        auto* report = new QVBoxLayout;
        auto* reload = new QPushButton("更新");
        auto* clear = new QPushButton("清除統計…");
        auto refresh = [report, clear, shape, legends](bool remove) {
          auto page = TypingReport(remove, shape ? shape->currentIndex() : 0, legends ? legends->currentIndex() : 0);
          clear->setEnabled(page.canClear);
          if (auto* item = report->takeAt(0)) {
            delete item->widget();
            delete item;
          }
          report->addWidget(StatsCard(page));
        };
        for (auto* choice : {shape, legends})
          if (choice) QObject::connect(choice, qOverload<int>(&QComboBox::currentIndexChanged), clear, [refresh] { refresh(false); });
        QObject::connect(reload, &QPushButton::clicked, clear, [refresh] { refresh(false); });
        QObject::connect(clear, &QPushButton::clicked, [clear, refresh] {
          if (QMessageBox::question(clear, Interface::Tr("打字統計"), Interface::Tr("清除所有打字統計？此操作無法復原。"), QMessageBox::Yes | QMessageBox::No,
                                    QMessageBox::No) == QMessageBox::Yes) refresh(true);
        });
        form->addRow(bold(row.title), reload);
        form->addRow(report);
        form->addRow(clear);
        refresh(false);
      } else if (row.kind == Row::kShowFolder) {
        auto* show = new QPushButton("顯示");
        QObject::connect(show, &QPushButton::clicked, [show] {
          std::filesystem::path folder = MadeUserFolder();
          if (folder.empty() || !QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(folder.string())))) {
            show->setText(Interface::Tr("無法開啟"));
          }
        });
        form->addRow(label(row.title), show);
      } else if (row.kind == Row::kRestore) {
        auto* restore = new QPushButton("恢復…");
        restore->setEnabled(available);
        QObject::connect(restore, &QPushButton::clicked, [&controller, &showConfig, restore] {
          QMessageBox question(QMessageBox::Question, "Project Key 設定", Interface::Tr(kRestoreTitle), QMessageBox::NoButton, restore->window());
          question.setInformativeText(Interface::Tr(kRestoreBody));
          QPushButton* settings = question.addButton(Interface::Tr("恢復設定"), QMessageBox::AcceptRole);
          QPushButton* data = question.addButton(Interface::Tr("一併刪除資料"), QMessageBox::DestructiveRole);
          question.setDefaultButton(question.addButton(Interface::Tr("取消"), QMessageBox::RejectRole));
          question.exec();
          if (question.clickedButton() != settings && question.clickedButton() != data) return;
          QDBusInterface engine(kFcitx, "/projectkey", "org.projectkey.Engine");
          if (engine.call("ResetSettings").type() != QDBusMessage::ReplyMessage) return Unsaved(restore);
          QVariantMap config = ReadConfig(controller);
          for (const auto& show : showConfig) show(config);
          if (question.clickedButton() != data) return;
          if (!RemoveUserData()) restore->setText(Interface::Tr("無法刪除資料"));
          engine.call("ClearChoices");
        });
        form->addRow(label(row.title), restore);
      } else {
        auto* manage = new QPushButton("管理…");
        QObject::connect(manage, &QPushButton::clicked, [manage] { ShowLearningRecords(manage); });
        form->addRow(label(row.title), manage);
      }
      if (row.detail) {
        auto* detail = note(row.detail);
        if (pair) detail->setWordWrap(true);
        form->addRow(QString(), detail);
        if (row.kind == Row::kToggle) gated.back().detail = detail;
      }
    }
  }
  refreshEnabled(config);
  showConfig.push_back(refreshEnabled);  // last: after 恢復原廠設定, with the controls shown again
  auto updateUIHolder = std::make_unique<QtUpdateUI>();
  QtUpdateUI* updateUI = updateUIHolder.get();
  updateUI->network = &network;
  if (updatesColumn) {
    auto* topCard = new QFrame;
    topCard->setFrameShape(QFrame::StyledPanel);
    auto* topLayout = new QVBoxLayout(topCard);
    topLayout->setContentsMargins(12, 12, 12, 12);
    auto* topRow = new QHBoxLayout;
    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(2);
    updateUI->title = bold("正在檢查更新…");
    updateUI->subtitle = note(QString(Interface::Tr("目前版本 v")).append("%1").arg(PROJECTKEY_VERSION).toUtf8().constData());
    titleCol->addWidget(updateUI->title);
    titleCol->addWidget(updateUI->subtitle);
    topRow->addLayout(titleCol, 1);
    updateUI->actions = new QHBoxLayout;
    topRow->addLayout(updateUI->actions);
    topLayout->addLayout(topRow);
    updateUI->whatsNewBox = new QVBoxLayout;
    topLayout->addLayout(updateUI->whatsNewBox);
    updatesColumn->addWidget(topCard);

    QFormLayout* updatePrefs = newForm(updatesColumn);
    QLabel* prefsHeading = bold("更新設定");
    prefsHeading->setContentsMargins(0, prefsHeading->fontMetrics().height(), 0, 0);
    updatePrefs->addRow(prefsHeading);
    addToggle(updatePrefs, kCheckForUpdatesRow);
    auto* models = new QLabel(QString::fromStdString(Interface::Label(InstalledModelsText())));
    updatePrefs->addRow("選字模型：", models);
    CheckForModels(network, models);

    QLabel* historyHeading = bold("歷史更新紀錄");
    historyHeading->setContentsMargins(0, historyHeading->fontMetrics().height(), 0, 0);
    updatesColumn->addWidget(historyHeading);
    updateUI->historyBox = new QVBoxLayout;
    updateUI->historyBox->setSpacing(6);
    updatesColumn->addLayout(updateUI->historyBox);
    PopulateQtHistory(updateUI, LoadQtBundledChangelog());
    CheckForUpdateQt(updateUI);
  }

  auto* version = new QLabel(PROJECTKEY_VERSION);
  version->setTextInteractionFlags(Qt::TextSelectableByMouse);
  about->addRow(bold("專案資訊"));
  about->addRow("版本：", version);
  auto* openWelcome = new QPushButton("開啟");
  about->addRow("歡迎視窗：", openWelcome);
  QObject::connect(openWelcome, &QPushButton::clicked, [&app] { QProcess::startDetached(app.applicationFilePath(), {"--welcome"}); });
  auto* openWhatsNew = new QPushButton("開啟");
  about->addRow("更新摘要：", openWhatsNew);
  QObject::connect(openWhatsNew, &QPushButton::clicked, [&app] { QProcess::startDetached(app.applicationFilePath(), {"--whats-new"}); });
  auto* diagnostics = new QPushButton("自我診斷");
  about->addRow(diagnostics);
  QObject::connect(diagnostics, &QPushButton::clicked, &window, [&] {
    const auto snapshot = ReadConfig(controller);
    const auto report = Diagnostics(false, !snapshot.isEmpty(), [&](const char* key) {
      return Text(snapshot.value(key)).toStdString();
    });
    QDialog dialog(&window);
    dialog.setWindowTitle(Interface::Tr("自我診斷"));
    auto* column = new QVBoxLayout(&dialog);
    column->addWidget(new QLabel(Interface::Tr("僅在本機產生。分享前請確認內容。")));
    auto* preview = new QPlainTextEdit(QString::fromStdString(report));
    preview->setReadOnly(true);
    column->addWidget(preview);
    auto* copy = new QPushButton(Interface::Tr("複製診斷資訊"));
    column->addWidget(copy);
    QObject::connect(copy, &QPushButton::clicked, &dialog, [copy, preview] {
      QGuiApplication::clipboard()->setText(preview->toPlainText());
      copy->setText(Interface::Tr("已複製"));
    });
    auto* done = new QPushButton(Interface::Tr("完成"));
    column->addWidget(done);
    QObject::connect(done, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.resize(520, 540);
    dialog.exec();
  });
  about->addRow("授權：", new QLabel("MITNC-1.0"));
  auto* repo = new QLabel(QString("<a href=\"%1\">KoukeNeko/Project-Key</a>").arg(kRepository));
  repo->setOpenExternalLinks(true);
  about->addRow("GitHub：", repo);
  auto* sponsor = new QLabel(QString("<a href=\"%1\">Buy Me a Coffee</a>").arg(kSponsorUrl));
  sponsor->setOpenExternalLinks(true);
  about->addRow("贊助 Project Key：", sponsor);
  auto* privacy = new QLabel(QString("<a href=\"%1\">PRIVACY.md</a>").arg(kPrivacyUrl));
  privacy->setOpenExternalLinks(true);
  about->addRow("隱私權政策：", privacy);
  auto* engine = new QLabel(QString("<a href=\"%1\">McBopomofo</a>").arg(kEngineUrl));
  engine->setOpenExternalLinks(true);
  about->addRow("引擎與詞庫：", engine);

  auto people = Contributors();
  if (!people.empty()) {
    about->addRow(bold("貢獻者"));
    auto addSubgroup = [&](const char* title, const char* role) {
      auto* grid = new QGridLayout;
      int index = 0;
      for (const auto& person : people) {
        if (person.role != role) continue;
        auto* button = new QPushButton(QString::fromStdString(person.name));
        button->setFlat(true);
        button->setStyleSheet("text-align: left; padding: 6px;");
        QPixmap photo(QString::fromStdString(person.avatar));
        if (!photo.isNull()) {
          QPixmap circle(photo.size());
          circle.fill(Qt::transparent);
          QPainter painter(&circle);
          painter.setRenderHint(QPainter::Antialiasing);
          painter.setPen(Qt::NoPen);
          painter.setBrush(QBrush(photo));
          painter.drawEllipse(circle.rect());
          painter.end();
          button->setIcon(QIcon(circle));
          button->setIconSize(QSize(32, 32));
        }
        QObject::connect(button, &QPushButton::clicked, [url = QString::fromStdString(person.profile)] {
          QDesktopServices::openUrl(QUrl(url));
        });
        grid->addWidget(button, index / 2, index % 2);
        ++index;
      }
      if (index == 0) {
        delete grid;
        return;
      }
      auto* sub = new QLabel(title);
      sub->setStyleSheet("color: palette(placeholder-text); font-size: 12px; margin-top: 6px;");
      about->addRow(sub);
      about->addRow(grid);
    };
    addSubgroup("程式碼貢獻", "code");
    addSubgroup("額外協助", "extra");
    addSubgroup("問題回報與建議", "issue");
  }
  // Each tab as tall as its rows, capped so the scrollable Updates history never stretches the window.
  QScreen* screen = window.screen() ? window.screen() : QGuiApplication::primaryScreen();
  int room = screen ? std::min(740, screen->availableGeometry().height() - 100) : 740;  // the title bar and the margins
  for (QScrollArea* scroll : pages) {
    scroll->widget()->setMinimumWidth(460);
    QSize size = scroll->widget()->sizeHint();
    int bar = size.height() > room ? scroll->verticalScrollBar()->sizeHint().width() : 0;
    scroll->setMinimumSize(scroll == pages.front() ? 480 : size.width() + bar, std::min(size.height(), room));
  }
  sidebar->setCurrentRow(1);  // First item after the language heading.
  AddSearch(side, sidebar, pages, pageTitles);
  window.resize(screen ? std::min(940, screen->availableGeometry().width() - 32) : 940, room);
  TranslateWindow(window);
  window.show();
  return QApplication::exec();
}

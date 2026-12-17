#include "SettingsPage.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

#include "Analytics.h"
#include "BookingActions.h"
#include "ChartWidget.h"
#include "Dialogs.h"
#include "Exceptions.h"
#include "GuiUtils.h"
#include "Icons.h"
#include "Report.h"
#include "Theme.h"
#include "TimeUtils.h"
#include "TimelineView.h"


SettingsPage::SettingsPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void SettingsPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    layout->addWidget(make_section_title("Оформление и поведение", page));
    auto* form = new QFormLayout();

    theme_combo_ = new QComboBox(page);
    for (const Palette& palette : theme_presets()) {
        theme_combo_->addItem(palette.name);
    }
    theme_combo_->setCurrentText(ctx_.settings.theme);
    form->addRow("Тема:", theme_combo_);

    auto* accent_row = new QHBoxLayout();
    accent_button_ = new QPushButton("Выбрать цвет…", page);
    auto* reset = new QPushButton("Сбросить", page);
    accent_row->addWidget(accent_button_);
    accent_row->addWidget(reset);
    accent_row->addStretch();
    form->addRow("Акцентный цвет:", accent_row);
    pending_accent_ = ctx_.settings.accent;
    if (!pending_accent_.isEmpty()) {
        accent_button_->setText(pending_accent_);
    }

    font_spin_ = new QSpinBox(page);
    font_spin_->setRange(10, 20);
    font_spin_->setValue(ctx_.settings.font_px);
    font_spin_->setSuffix(" px");
    form->addRow("Размер шрифта:", font_spin_);

    refresh_spin_ = new QSpinBox(page);
    refresh_spin_->setRange(2, 60);
    refresh_spin_->setValue(ctx_.settings.refresh_sec);
    refresh_spin_->setSuffix(" сек");
    form->addRow("Автообновление карты:", refresh_spin_);

    club_edit_ = new QLineEdit(ctx_.settings.club_name, page);
    if (is_owner()) {
        form->addRow("Название клуба:", club_edit_);
    } else {
        club_edit_->hide();  // название клуба меняет только владелец
    }
    layout->addLayout(form);

    auto* apply = new QPushButton("Применить и сохранить", page);
    apply->setObjectName("accent");
    layout->addWidget(apply, 0, Qt::AlignLeft);

    layout->addSpacing(12);
    auto* data_title = make_section_title("Данные", page);
    layout->addWidget(data_title);
    auto* path_label = new QLabel("Папка данных: " + QDir(QString::fromStdString(ctx_.data_dir)).absolutePath(), page);
    path_label->setObjectName("muted");
    path_label->setWordWrap(true);
    path_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(path_label);

    auto* data_buttons = new QHBoxLayout();
    auto* open_folder = new QPushButton("Открыть папку с данными", page);
    auto* backup = new QPushButton("Создать резервную копию", page);
    data_buttons->addWidget(open_folder);
    data_buttons->addWidget(backup);
    data_buttons->addStretch();
    layout->addLayout(data_buttons);
    layout->addStretch();
    if (!is_owner()) {  // файлы данных (в т.ч. хэши паролей) - только владельцу
        data_title->hide();
        path_label->hide();
        open_folder->hide();
        backup->hide();
    }

    connect(accent_button_, &QPushButton::clicked, this, [this] { on_pick_accent(); });
    connect(reset, &QPushButton::clicked, this, [this] { on_reset_accent(); });
    connect(apply, &QPushButton::clicked, this, [this] { on_apply_settings(); });
    connect(open_folder, &QPushButton::clicked, this, [this] { on_open_data_folder(); });
    connect(backup, &QPushButton::clicked, this, [this] { on_backup_data(); });
}

void SettingsPage::on_pick_accent() {
    const QColor start = pending_accent_.isEmpty() ? QColor(resolve_palette(ctx_.settings).accent) : QColor(pending_accent_);
    const QColor color = QColorDialog::getColor(start, this, "Акцентный цвет");
    if (color.isValid()) {
        pending_accent_ = color.name();
        accent_button_->setText(pending_accent_);
    }
}

void SettingsPage::on_reset_accent() {
    pending_accent_.clear();
    accent_button_->setText("Выбрать цвет…");
}

void SettingsPage::on_apply_settings() {
    ctx_.settings.theme = theme_combo_->currentText();
    ctx_.settings.accent = pending_accent_;
    ctx_.settings.font_px = font_spin_->value();
    ctx_.settings.refresh_sec = refresh_spin_->value();
    if (is_owner()) {
        ctx_.settings.club_name =
            club_edit_->text().trimmed().isEmpty() ? QString("GAME CENTER") : club_edit_->text().trimmed();
    }

    QDir().mkpath(QString::fromStdString(ctx_.data_dir));
    ctx_.settings.save(ctx_.settings_path);
    apply_theme(ctx_.settings);

    emit settings_applied();  // главное окно обновит логотип, таймер, значки и страницы
    if (!is_client()) {
        note("Изменены настройки оформления");
        commit();
    }
}

void SettingsPage::on_open_data_folder() {
    const QString path = QDir(QString::fromStdString(ctx_.data_dir)).absolutePath();
    QDir().mkpath(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void SettingsPage::on_backup_data() {
    const QDir source(QString::fromStdString(ctx_.data_dir));
    const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
    const QString target_path = source.absoluteFilePath("backup_" + stamp);
    if (!QDir().mkpath(target_path)) {
        QMessageBox::warning(this, "Резервная копия", "Не удалось создать папку копии.");
        return;
    }
    int copied = 0;
    for (const QFileInfo& info : source.entryInfoList(QStringList() << "*.txt" << "*.log" << "*.ini", QDir::Files)) {
        if (QFile::copy(info.absoluteFilePath(), target_path + "/" + info.fileName())) {
            ++copied;
        }
    }
    note("Резервная копия данных: " + target_path);
    QMessageBox::information(this, "Резервная копия",
                             "Скопировано файлов: " + QString::number(copied) + "\n" + target_path);
}

#include "ReportsPage.h"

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


ReportsPage::ReportsPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void ReportsPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* buttons = new QHBoxLayout();
    auto* generate = new QPushButton("Сформировать отчёт", page);
    generate->setObjectName("accent");
    auto* save = new QPushButton("Сохранить в файл…", page);
    auto* notepad = new QPushButton("Открыть в Блокноте", page);
    auto* load = new QPushButton("Загрузить из файла…", page);
    connect(generate, &QPushButton::clicked, this, [this] { on_report_generate(); });
    connect(save, &QPushButton::clicked, this, [this] { on_report_save(); });
    connect(notepad, &QPushButton::clicked, this, [this] { on_report_open_notepad(); });
    connect(load, &QPushButton::clicked, this, [this] { on_report_load(); });
    buttons->addWidget(generate);
    buttons->addWidget(save);
    buttons->addWidget(notepad);
    buttons->addWidget(load);
    buttons->addStretch();
    layout->addLayout(buttons);

    report_edit_ = new QPlainTextEdit(page);
    report_edit_->setFont(QFont("Consolas", 10));
    report_edit_->setPlaceholderText("Нажмите «Сформировать отчёт» — здесь появится сводка по клубу.");
    layout->addWidget(report_edit_, 1);
}

void ReportsPage::on_report_generate() {
    run_guarded([this] {
        report_edit_->setPlainText(qs(gc::build_text_report(center_, gc::timeutil::now_minutes())));
    });
}

void ReportsPage::on_report_save() {
    if (report_edit_->toPlainText().isEmpty()) {
        on_report_generate();
    }
    const QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm");
    const QString path = QFileDialog::getSaveFileName(this, "Сохранить отчёт", data_path("report_" + stamp + ".txt"),
                                                      "Текстовые файлы (*.txt)");
    if (path.isEmpty()) {
        return;
    }
    if (!write_text_file(path, report_edit_->toPlainText())) {
        QMessageBox::warning(this, "Отчёт", "Не удалось записать файл.");
        return;
    }
    note("Сохранён отчёт: " + path);
    QMessageBox::information(this, "Отчёт", "Отчёт сохранён:\n" + path);
}

void ReportsPage::on_report_open_notepad() {
    if (report_edit_->toPlainText().isEmpty()) {
        on_report_generate();
    }
    QDir().mkpath(QString::fromStdString(ctx_.data_dir));
    const QString path = QDir(QString::fromStdString(ctx_.data_dir)).absoluteFilePath("report_latest.txt");
    if (!write_text_file(path, report_edit_->toPlainText())) {
        QMessageBox::warning(this, "Отчёт", "Не удалось записать файл.");
        return;
    }
#ifdef Q_OS_WIN
    QProcess::startDetached("notepad.exe", QStringList() << QDir::toNativeSeparators(path));
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
#endif
}

void ReportsPage::on_report_load() {
    const QString path = QFileDialog::getOpenFileName(this, "Загрузить отчёт", QString::fromStdString(ctx_.data_dir),
                                                      "Текстовые файлы (*.txt *.csv);;Все файлы (*)");
    if (path.isEmpty()) {
        return;
    }
    QString text;
    if (!read_text_file(path, &text)) {
        QMessageBox::warning(this, "Отчёт", "Не удалось прочитать файл.");
        return;
    }
    report_edit_->setPlainText(text);
}

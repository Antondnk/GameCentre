#include "FinancePage.h"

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


FinancePage::FinancePage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void FinancePage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    transactions_table_ = make_table(page, {"№", "Время", "Клиент", "Тип", "Категория", "Сумма", "Описание"});
    layout->addWidget(transactions_table_, 1);

    auto* bottom = new QHBoxLayout();
    revenue_label_ = new QLabel(page);
    revenue_label_->setObjectName("sectionTitle");
    bottom->addWidget(revenue_label_);
    bottom->addStretch();
    auto* csv = new QPushButton("Экспорт в CSV (Excel)", page);
    connect(csv, &QPushButton::clicked, this, [this] { on_export_csv(); });
    bottom->addWidget(csv);
    layout->addLayout(bottom);
}

void FinancePage::refresh() {
    auto entries = center_.transactions().entries().values();
    std::reverse(entries.begin(), entries.end());
    transactions_table_->setRowCount(static_cast<int>(entries.size()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const int row = static_cast<int>(i);
        const auto client = center_.users().find(entry->client_id());
        set_cell(transactions_table_, row, 0, QString::number(entry->id()));
        set_cell(transactions_table_, row, 1, qs(gc::timeutil::format_datetime(entry->timestamp())));
        set_cell(transactions_table_, row, 2, client ? qs(client->login()) : QString::number(entry->client_id()));
        set_cell(transactions_table_, row, 3, qs(gc::to_string(entry->type())));
        set_cell(transactions_table_, row, 4, qs(gc::category_title(entry->category())));
        set_cell(transactions_table_, row, 5, money_text(entry->amount()));
        set_cell(transactions_table_, row, 6, qs(entry->description()));
    }
    revenue_label_->setText("Выручка (списания − возвраты): " + money_text(center_.transactions().total_revenue()));
}

void FinancePage::on_export_csv() {
    const QString path = QFileDialog::getSaveFileName(this, "Экспорт транзакций", data_path("transactions.csv"),
                                                      "CSV (*.csv)");
    if (path.isEmpty()) {
        return;
    }
    if (!write_text_file(path, qs(gc::build_transactions_csv(center_)))) {
        QMessageBox::warning(this, "Экспорт", "Не удалось записать файл.");
        return;
    }
    note("Экспорт транзакций: " + path);
    QMessageBox::information(this, "Экспорт", "Файл сохранён:\n" + path);
}

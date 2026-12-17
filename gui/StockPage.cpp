#include "StockPage.h"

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


StockPage::StockPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void StockPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    stock_table_ = make_table(page, {"ID", "Название", "Категория", "Цена", "Остаток"});
    layout->addWidget(stock_table_, 1);

    auto* buttons = new QHBoxLayout();
    auto* add = new QPushButton("+ Новый товар", page);
    add->setObjectName("accent");
    auto* restock = new QPushButton("Пополнить склад", page);
    auto* remove = new QPushButton("Удалить товар", page);
    remove->setObjectName("danger");
    remove->setVisible(is_owner());  // удалять товары может только владелец
    connect(add, &QPushButton::clicked, this, [this] { on_add_product(); });
    connect(restock, &QPushButton::clicked, this, [this] { on_restock_product(); });
    connect(remove, &QPushButton::clicked, this, [this] { on_remove_product(); });
    buttons->addStretch();
    buttons->addWidget(add);
    buttons->addWidget(restock);
    buttons->addWidget(remove);
    layout->addLayout(buttons);
}

void StockPage::refresh() {
    const auto products = center_.products().values();
    const int selected = selected_id(stock_table_);
    stock_table_->setRowCount(static_cast<int>(products.size()));
    for (std::size_t i = 0; i < products.size(); ++i) {
        const auto& product = products[i];
        const int row = static_cast<int>(i);
        set_cell(stock_table_, row, 0, QString::number(product->id()));
        set_cell(stock_table_, row, 1, qs(product->name()));
        set_cell(stock_table_, row, 2, qs(product->category()));
        set_cell(stock_table_, row, 3, money_text(product->price()));
        set_cell(stock_table_, row, 4, QString::number(product->stock()));
        if (product->id() == selected) {
            stock_table_->selectRow(row);
        }
    }
}

void StockPage::on_add_product() {
    run_guarded([this] {
        ProductDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        center_.add_product(dialog.name(), dialog.category(), dialog.price(), dialog.stock());
        note(qs("Добавлен товар: " + dialog.name()));
        commit();
        refresh_all();
    });
}

void StockPage::on_restock_product() {
    run_guarded([this] {
        const int id = selected_id(stock_table_);
        if (id < 0) {
            QMessageBox::information(this, "Склад", "Выберите товар в таблице.");
            return;
        }
        bool ok = false;
        const int quantity = QInputDialog::getInt(this, "Пополнение склада", "Сколько добавить:", 10, 1, 100000, 1, &ok);
        if (!ok) {
            return;
        }
        center_.restock_product(id, quantity);
        note("Пополнен склад: товар #" + QString::number(id) + " +" + QString::number(quantity));
        commit();
        refresh_all();
    });
}

void StockPage::on_remove_product() {
    run_guarded([this] {
        const int id = selected_id(stock_table_);
        if (id < 0) {
            QMessageBox::information(this, "Склад", "Выберите товар в таблице.");
            return;
        }
        if (QMessageBox::question(this, "Удаление", "Удалить выбранный товар?") != QMessageBox::Yes) {
            return;
        }
        center_.remove_product(id);
        note("Удалён товар #" + QString::number(id));
        commit();
        refresh_all();
    });
}

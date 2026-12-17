#include "ClientsPage.h"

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


ClientsPage::ClientsPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void ClientsPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    clients_table_ = make_table(page, {"ID", "Логин", "ФИО", "Возраст", "Баланс", "Потрачено", "Уровень", "Скидка"});
    layout->addWidget(clients_table_, 1);

    auto* buttons = new QHBoxLayout();
    auto* add = new QPushButton("+ Новый клиент", page);
    add->setObjectName("accent");
    auto* deposit = new QPushButton("Пополнить счёт", page);
    auto* discount = new QPushButton("Задать скидку", page);
    connect(add, &QPushButton::clicked, this, [this] { on_new_client(); });
    connect(deposit, &QPushButton::clicked, this, [this] { on_client_deposit_clicked(); });
    connect(discount, &QPushButton::clicked, this, [this] { on_client_discount_clicked(); });
    buttons->addStretch();
    buttons->addWidget(add);
    buttons->addWidget(deposit);
    buttons->addWidget(discount);
    layout->addLayout(buttons);
}

void ClientsPage::refresh() {
    const gc::Minutes now = gc::timeutil::now_minutes();
    const int selected = selected_id(clients_table_);
    std::vector<std::shared_ptr<gc::Client>> clients;
    for (const auto& user : center_.users().values()) {
        if (auto client = std::dynamic_pointer_cast<gc::Client>(user)) {
            clients.push_back(client);
        }
    }
    clients_table_->setRowCount(static_cast<int>(clients.size()));
    for (std::size_t i = 0; i < clients.size(); ++i) {
        const auto& client = clients[i];
        const int row = static_cast<int>(i);
        const gc::LoyaltyLevel level = center_.loyalty_level(client->id());
        set_cell(clients_table_, row, 0, QString::number(client->id()));
        set_cell(clients_table_, row, 1, qs(client->login()));
        set_cell(clients_table_, row, 2, qs(client->full_name()));
        set_cell(clients_table_, row, 3, QString::number(client->age_on(now / gc::kMinutesPerDay)));
        set_cell(clients_table_, row, 4, money_text(client->balance()));
        set_cell(clients_table_, row, 5, money_text(level.spent));
        set_cell(clients_table_, row, 6, qs(level.name));
        set_cell(clients_table_, row, 7, QString::number(center_.effective_discount(*client)) + "%");
        if (client->id() == selected) {
            clients_table_->selectRow(row);
        }
    }
}

void ClientsPage::on_new_client() {
    run_guarded([this] {
        ClientDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        center_.register_client(dialog.login(), dialog.password(), dialog.full_name(), dialog.birth_days());
        note("Зарегистрирован клиент: " + qs(dialog.login()));
        commit();
        refresh_all();
    });
}

void ClientsPage::on_client_deposit_clicked() {
    run_guarded([this] {
        const int id = selected_id(clients_table_);
        if (id < 0) {
            QMessageBox::information(this, "Пополнение", "Выберите клиента в таблице.");
            return;
        }
        bool ok = false;
        const double amount =
            QInputDialog::getDouble(this, "Пополнение счёта", "Сумма, BYN:", 10.0, 0.01, 100000.0, 2, &ok);
        if (!ok) {
            return;
        }
        center_.deposit(id, gc::Money::from_double(amount), gc::timeutil::now_minutes());
        commit();
        refresh_all();
    });
}

void ClientsPage::on_client_discount_clicked() {
    run_guarded([this] {
        const int id = selected_id(clients_table_);
        if (id < 0) {
            QMessageBox::information(this, "Скидка", "Выберите клиента в таблице.");
            return;
        }
        bool ok = false;
        const int percent = QInputDialog::getInt(this, "Скидка клиента", "Скидка, % (0-50):", 0, 0, 50, 1, &ok);
        if (!ok) {
            return;
        }
        center_.get_client(id)->set_discount_percent(percent);
        note("Скидка клиента #" + QString::number(id) + ": " + QString::number(percent) + "%");
        commit();
        refresh_all();
    });
}

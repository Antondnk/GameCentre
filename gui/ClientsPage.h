#pragma once

#include "BasePage.h"

class QTableWidget;

class ClientsPage : public BasePage {
    Q_OBJECT

public:
    explicit ClientsPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Клиенты"; }
    QString icon_tag() const override { return "CLIENTS"; }
    void refresh() override;

private:
    void build();
    void on_new_client();
    void on_client_deposit_clicked();
    void on_client_discount_clicked();

    QTableWidget* clients_table_ = nullptr;
};

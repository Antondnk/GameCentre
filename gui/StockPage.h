#pragma once

#include "BasePage.h"

class QTableWidget;

class StockPage : public BasePage {
    Q_OBJECT

public:
    explicit StockPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Склад и товары"; }
    QString icon_tag() const override { return "BOX"; }
    void refresh() override;

private:
    void build();
    void on_add_product();
    void on_restock_product();
    void on_remove_product();

    QTableWidget* stock_table_ = nullptr;
};

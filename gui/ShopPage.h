#pragma once

#include "BasePage.h"

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QScrollArea;
class QResizeEvent;
class QShowEvent;

class ShopPage : public BasePage {
    Q_OBJECT

public:
    explicit ShopPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Магазин и бар"; }
    QString icon_tag() const override { return "CART"; }
    void refresh() override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    int shop_columns() const;
    void build();
    void on_buy_clicked(int product_id, int quantity);

    QScrollArea* shop_scroll_ = nullptr;
    QWidget* shop_container_ = nullptr;
    QGridLayout* shop_grid_ = nullptr;
    QComboBox* shop_category_ = nullptr;
    QLineEdit* shop_search_ = nullptr;
    QLabel* shop_info_ = nullptr;
    QString shop_signature_;
    int shop_cols_ = 0;
};

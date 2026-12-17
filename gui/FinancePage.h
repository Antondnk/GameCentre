#pragma once

#include "BasePage.h"

class QLabel;
class QTableWidget;

class FinancePage : public BasePage {
    Q_OBJECT

public:
    explicit FinancePage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Финансы"; }
    QString icon_tag() const override { return "COINS"; }
    void refresh() override;

private:
    void build();
    void on_export_csv();

    QTableWidget* transactions_table_ = nullptr;
    QLabel* revenue_label_ = nullptr;
};

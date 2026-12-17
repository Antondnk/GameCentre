#pragma once

#include "BasePage.h"
#include <map>
#include <string>

class ChartWidget;
class QLabel;
class QTableWidget;

class DashboardPage : public BasePage {
    Q_OBJECT

public:
    explicit DashboardPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Рабочий стол"; }
    QString icon_tag() const override { return "DASH"; }
    void refresh() override;

private:
    void build();
    void set_stat(const std::string& key, const QString& text);

    ChartWidget* dash_revenue_chart_ = nullptr;
    ChartWidget* dash_hours_chart_ = nullptr;
    QTableWidget* upcoming_table_ = nullptr;
    std::map<std::string, QLabel*> stat_values_;
};

#pragma once

#include "BasePage.h"

class ChartWidget;
class QComboBox;

class AnalyticsPage : public BasePage {
    Q_OBJECT

public:
    explicit AnalyticsPage(AppContext& ctx, QWidget* parent = nullptr);

    QString title() const override { return "Аналитика"; }
    QString icon_tag() const override { return "CHART"; }
    void refresh() override;

private:
    void build();

    QComboBox* analytics_days_ = nullptr;
    ChartWidget* chart_days_ = nullptr;
    ChartWidget* chart_categories_ = nullptr;
    ChartWidget* chart_resources_ = nullptr;
    ChartWidget* chart_hours_ = nullptr;
    ChartWidget* chart_clients_ = nullptr;
    ChartWidget* chart_products_ = nullptr;
};

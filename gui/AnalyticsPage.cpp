#include "AnalyticsPage.h"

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

namespace {

QString bar_text(double value) {
    return QString::number(value, 'f', 1);
}

}  // namespace

AnalyticsPage::AnalyticsPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void AnalyticsPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* top = new QHBoxLayout();
    top->addWidget(new QLabel("Период:", page));
    analytics_days_ = new QComboBox(page);
    analytics_days_->addItem("7 дней", 7);
    analytics_days_->addItem("14 дней", 14);
    analytics_days_->addItem("30 дней", 30);
    top->addWidget(analytics_days_);
    top->addStretch();
    layout->addLayout(top);

    auto* grid = new QGridLayout();
    grid->setSpacing(12);
    const auto make_chart = [&](ChartWidget*& slot, const QString& title, ChartWidget::Orientation orientation) {
        slot = new ChartWidget(page);
        slot->set_title(title);
        slot->set_orientation(orientation);
        slot->setMinimumHeight(220);
    };
    make_chart(chart_days_, "Выручка по дням, BYN", ChartWidget::Orientation::Vertical);
    make_chart(chart_categories_, "Выручка по направлениям, BYN", ChartWidget::Orientation::Horizontal);
    make_chart(chart_resources_, "Загрузка ресурсов, часов брони", ChartWidget::Orientation::Horizontal);
    make_chart(chart_hours_, "В какое время бронируют", ChartWidget::Orientation::Vertical);
    make_chart(chart_clients_, "Топ клиентов по тратам, BYN", ChartWidget::Orientation::Horizontal);
    make_chart(chart_products_, "Популярные товары, шт.", ChartWidget::Orientation::Horizontal);
    grid->addWidget(chart_days_, 0, 0);
    grid->addWidget(chart_categories_, 0, 1);
    grid->addWidget(chart_resources_, 1, 0);
    grid->addWidget(chart_hours_, 1, 1);
    grid->addWidget(chart_clients_, 2, 0);
    grid->addWidget(chart_products_, 2, 1);

    auto* scroll_content = new QWidget(page);
    scroll_content->setLayout(grid);
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setWidget(scroll_content);
    layout->addWidget(scroll, 1);

    connect(analytics_days_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refresh(); });
}

void AnalyticsPage::refresh() {
    const int days = analytics_days_->currentData().toInt();
    const gc::AnalyticsReport report = gc::compute_analytics(center_, gc::timeutil::now_minutes(), days);

    std::vector<ChartWidget::Bar> bars;
    for (const gc::DailyValue& day : report.revenue_by_day) {
        const QDate date = QDate(1970, 1, 1).addDays(static_cast<int>(day.day));
        bars.push_back({date.toString("dd.MM"), day.value, bar_text(day.value)});
    }
    chart_days_->set_data(std::move(bars));

    bars.clear();
    for (const gc::NamedValue& item : report.revenue_by_category) {
        bars.push_back({qs(item.name), item.value, bar_text(item.value)});
    }
    chart_categories_->set_data(std::move(bars));

    bars.clear();
    for (const gc::NamedValue& item : report.booked_hours_by_resource) {
        bars.push_back({qs(item.name), item.value, bar_text(item.value) + " ч"});
    }
    chart_resources_->set_data(std::move(bars));

    bars.clear();
    for (int hour = 0; hour < 24; ++hour) {
        const int count = report.bookings_by_hour[static_cast<std::size_t>(hour)];
        bars.push_back({QString::number(hour), static_cast<double>(count), QString::number(count)});
    }
    chart_hours_->set_data(std::move(bars));

    bars.clear();
    for (const gc::NamedValue& item : report.top_clients) {
        bars.push_back({qs(item.name), item.value, bar_text(item.value)});
    }
    chart_clients_->set_data(std::move(bars));

    bars.clear();
    for (const gc::NamedValue& item : report.top_products) {
        bars.push_back({qs(item.name), item.value, QString::number(static_cast<int>(item.value))});
    }
    chart_products_->set_data(std::move(bars));
}

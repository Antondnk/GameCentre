#include "HallMapPage.h"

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

QString zone_button_style(gc::ResourceStatus status) {
    const Palette& palette = current_palette();
    const QString color = status_color_hex(static_cast<int>(status));
    return "QPushButton { background-color: " + palette.panel + "; border: 2px solid " + color +
           "; border-radius: 12px; color: " + palette.text + "; font-weight: bold; text-align: left; padding: 6px 10px; }"
           "QPushButton:hover { background-color: " + palette.hover + "; }";
}

}  // namespace

HallMapPage::HallMapPage(AppContext& ctx, BookingActions& actions, QWidget* parent)
    : BasePage(ctx, parent),
      actions_(actions) {
    build();
}

void HallMapPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* legend = new QLabel(
        "<span style='color:#2ecc71'>●</span> свободен &nbsp;&nbsp; "
        "<span style='color:#ef5350'>●</span> занят &nbsp;&nbsp; "
        "<span style='color:#fbc02d'>●</span> забронирован &nbsp;&nbsp; "
        "<span style='color:#7b8094'>●</span> на обслуживании &nbsp;&nbsp;—&nbsp;&nbsp; "
        "нажмите на зону, чтобы увидеть характеристики и действия",
        page);
    legend->setObjectName("muted");
    layout->addWidget(legend);

    map_scroll_ = new QScrollArea(page);
    map_scroll_->setWidgetResizable(true);
    layout->addWidget(map_scroll_, 1);
    rebuild_zones();
}

// Пересоздаёт кнопки зон (вызывается при создании страницы и после добавления/удаления ресурсов).
void HallMapPage::rebuild_zones() {
    zone_buttons_.clear();
    zone_state_cache_.clear();
    auto* inner = new QWidget();
    auto* inner_layout = new QVBoxLayout(inner);

    std::map<std::string, std::pair<QGridLayout*, int>> grids;
    constexpr int kColumns = 4;
    for (const auto& resource : center_.resources().values()) {
        auto found = grids.find(resource->kind());
        if (found == grids.end()) {
            auto* box = new QGroupBox(qs(resource->kind()), inner);
            auto* grid = new QGridLayout(box);
            grid->setSpacing(10);
            inner_layout->addWidget(box);
            found = grids.emplace(resource->kind(), std::make_pair(grid, 0)).first;
        }
        auto* button = new QPushButton(inner);
        button->setMinimumSize(210, 78);
        button->setIconSize(QSize(40, 40));
        const int index = found->second.second++;
        found->second.first->addWidget(button, index / kColumns, index % kColumns);

        const int resource_id = resource->id();
        connect(button, &QPushButton::clicked, this, [this, resource_id] { on_zone_clicked(resource_id); });
        zone_buttons_[resource_id] = button;
    }
    inner_layout->addStretch();
    map_scroll_->setWidget(inner);
}

void HallMapPage::refresh() {
    const gc::Minutes now = gc::timeutil::now_minutes();
    center_.refresh_statuses(now);
    const Palette& palette = current_palette();
    for (const auto& entry : zone_buttons_) {
        const auto resource = center_.resources().find(entry.first);
        if (!resource) {
            continue;
        }
        const gc::ResourceStatus status = center_.get_device_status(entry.first, now);
        const QString text = qs(resource->name()) + "\n" + qs(gc::to_string(status)) + " · " +
                             money_text(resource->base_price()) + "/" + qs(resource->price_unit());
        const QString state = text + status_color_hex(static_cast<int>(status)) + palette.panel;
        if (zone_state_cache_[entry.first] == state) {
            continue;  // ничего не изменилось - не перерисовываем
        }
        zone_state_cache_[entry.first] = state;
        entry.second->setText(text);
        entry.second->setIcon(make_icon(icon_tag_for(*resource), QColor(status_color_hex(static_cast<int>(status))), 40));
        entry.second->setStyleSheet(zone_button_style(status));
    }
}

void HallMapPage::on_zone_clicked(int resource_id) {
    run_guarded([this, resource_id] {
        const auto resource = center_.resources().get(resource_id);
        const gc::Minutes now = gc::timeutil::now_minutes();
        const gc::ResourceStatus status = center_.get_device_status(resource_id, now);

        QMessageBox box(this);
        box.setWindowTitle(qs(resource->name()));
        box.setIconPixmap(make_icon_pixmap(icon_tag_for(*resource), QColor(current_palette().accent), 56));
        box.setText(qs(resource->describe()) + "\n\nТекущий статус: " + qs(gc::to_string(status)));

        QPushButton* first = nullptr;
        QPushButton* second = nullptr;
        if (is_client()) {
            first = box.addButton("Начать сеанс", QMessageBox::ActionRole);
            second = box.addButton("Забронировать", QMessageBox::ActionRole);
        } else {
            first = box.addButton(resource->is_available() ? "На обслуживание" : "Вернуть в работу",
                                  QMessageBox::ActionRole);
            second = box.addButton("Освободить", QMessageBox::ActionRole);
        }
        box.addButton("Закрыть", QMessageBox::RejectRole);
        box.exec();

        const QAbstractButton* clicked = box.clickedButton();
        if (clicked == first && is_client()) {
            bool ok = false;
            const int minutes = QInputDialog::getInt(this, "Сеанс", "Длительность, мин:", 60, 1, 600, 15, &ok);
            if (!ok) {
                return;
            }
            int guests = 1;
            if (resource->capacity() > 1) {
                guests = QInputDialog::getInt(this, "Сеанс", "Участников:", 1, 1, resource->capacity(), 1, &ok);
                if (!ok) {
                    return;
                }
            }
            actions_.start_session_on(resource_id, minutes, guests);
        } else if (clicked == second && is_client()) {
            actions_.book_clicked(resource_id);
        } else if (clicked == first) {
            center_.set_zone_maintenance(resource_id, resource->is_available());
            commit();
            refresh_all();
        } else if (clicked == second) {
            resource->release();
            commit();
            refresh_all();
        }
    });
}

void HallMapPage::tick() {
    refresh();
}

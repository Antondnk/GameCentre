#include "ResourcesPage.h"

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


ResourcesPage::ResourcesPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

void ResourcesPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* info = new QLabel(
        "Здесь можно добавлять новые зоны и устройства (ПК, лазертаг, VR, консоли, бильярд и др.), менять цены и "
        "отправлять ресурсы на обслуживание — без консоли.",
        page);
    info->setObjectName("muted");
    info->setWordWrap(true);
    layout->addWidget(info);

    resources_table_ = make_table(page, {"ID", "Название", "Тип", "Цена", "Возраст", "Вместимость", "Статус"});
    layout->addWidget(resources_table_, 1);

    auto* buttons = new QHBoxLayout();
    auto* add = new QPushButton("+ Добавить ресурс", page);
    add->setObjectName("accent");
    auto* price = new QPushButton("Изменить цену", page);
    auto* maintenance = new QPushButton("Обслуживание вкл/выкл", page);
    auto* remove = new QPushButton("Удалить", page);
    remove->setObjectName("danger");
    remove->setVisible(is_owner());  // удалять ресурсы может только владелец
    connect(add, &QPushButton::clicked, this, [this] { on_add_resource(); });
    connect(price, &QPushButton::clicked, this, [this] { on_edit_price(); });
    connect(maintenance, &QPushButton::clicked, this, [this] { on_toggle_maintenance(); });
    connect(remove, &QPushButton::clicked, this, [this] { on_remove_resource(); });
    buttons->addStretch();
    buttons->addWidget(add);
    buttons->addWidget(price);
    buttons->addWidget(maintenance);
    buttons->addWidget(remove);
    layout->addLayout(buttons);
}

void ResourcesPage::refresh() {
    const gc::Minutes now = gc::timeutil::now_minutes();
    const int selected = selected_id(resources_table_);
    const auto resources = center_.resources().values();
    resources_table_->setRowCount(static_cast<int>(resources.size()));
    for (std::size_t i = 0; i < resources.size(); ++i) {
        const auto& resource = resources[i];
        const int row = static_cast<int>(i);
        set_cell(resources_table_, row, 0, QString::number(resource->id()));
        set_cell(resources_table_, row, 1, qs(resource->name()));
        set_cell(resources_table_, row, 2, qs(resource->kind()));
        set_cell(resources_table_, row, 3, money_text(resource->base_price()) + " / " + qs(resource->price_unit()));
        set_cell(resources_table_, row, 4,
                 QString::number(resource->min_age()) + "–" + QString::number(resource->max_age()));
        set_cell(resources_table_, row, 5, QString::number(resource->capacity()));
        set_cell(resources_table_, row, 6, qs(gc::to_string(center_.get_device_status(resource->id(), now))));
        if (resource->id() == selected) {
            resources_table_->selectRow(row);
        }
    }
}

void ResourcesPage::on_add_resource() {
    run_guarded([this] {
        AddResourceDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        const auto resource = dialog.create(center_.resources().next_id());
        center_.add_resource(resource);
        note("Добавлен ресурс: " + qs(resource->name()));
        commit();
        ctx_.resources_changed();  // карта зала пересоздаёт кнопки
        refresh_all();
    });
}

void ResourcesPage::on_edit_price() {
    run_guarded([this] {
        const int id = selected_id(resources_table_);
        if (id < 0) {
            QMessageBox::information(this, "Цена", "Выберите ресурс в таблице.");
            return;
        }
        const auto resource = center_.resources().get(id);
        bool ok = false;
        const double price = QInputDialog::getDouble(this, "Новая цена", "Цена, BYN:",
                                                     static_cast<double>(resource->base_price().cents()) / 100.0, 0.0,
                                                     10000.0, 2, &ok);
        if (!ok) {
            return;
        }
        center_.set_resource_price(id, gc::Money::from_double(price));
        note("Цена ресурса " + qs(resource->name()) + ": " + QString::number(price, 'f', 2));
        commit();
        refresh_all();
    });
}

void ResourcesPage::on_toggle_maintenance() {
    run_guarded([this] {
        const int id = selected_id(resources_table_);
        if (id < 0) {
            QMessageBox::information(this, "Обслуживание", "Выберите ресурс в таблице.");
            return;
        }
        const auto resource = center_.resources().get(id);
        center_.set_zone_maintenance(id, resource->is_available());
        note("Обслуживание ресурса " + qs(resource->name()));
        commit();
        refresh_all();
    });
}

void ResourcesPage::on_remove_resource() {
    run_guarded([this] {
        const int id = selected_id(resources_table_);
        if (id < 0) {
            QMessageBox::information(this, "Удаление", "Выберите ресурс в таблице.");
            return;
        }
        if (QMessageBox::question(this, "Удаление", "Удалить выбранный ресурс?") != QMessageBox::Yes) {
            return;
        }
        center_.remove_resource(id);
        note("Удалён ресурс #" + QString::number(id));
        commit();
        ctx_.resources_changed();  // карта зала пересоздаёт кнопки
        refresh_all();
    });
}

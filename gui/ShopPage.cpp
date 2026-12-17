#include "ShopPage.h"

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

// Бейдж наличия: цвет зависит от остатка.
QLabel* make_stock_badge(int stock, QWidget* parent) {
    QColor color(67, 160, 71);
    QString text = "В наличии: " + QString::number(stock);
    if (stock <= 0) {
        color = QColor(229, 57, 53);
        text = "Нет в наличии";
    } else if (stock <= 5) {
        color = QColor(251, 140, 0);
        text = "Осталось: " + QString::number(stock);
    }
    auto* badge = new QLabel(text, parent);
    badge->setStyleSheet(QString("background-color: rgba(%1,%2,%3,45); color: %4; border-radius: 9px; "
                                 "padding: 3px 9px; font-size: 11px; font-weight: bold;")
                             .arg(color.red())
                             .arg(color.green())
                             .arg(color.blue())
                             .arg(color.name()));
    return badge;
}

}  // namespace

ShopPage::ShopPage(AppContext& ctx, QWidget* parent)
    : BasePage(ctx, parent) {
    build();
}

int ShopPage::shop_columns() const {
    const int width = shop_scroll_ != nullptr ? shop_scroll_->viewport()->width() : 900;
    return std::max(1, std::min(5, width / 240));
}

void ShopPage::build() {
    QWidget* page = this;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* top = new QHBoxLayout();
    shop_info_ = new QLabel(page);
    shop_info_->setObjectName("muted");
    shop_search_ = new QLineEdit(page);
    shop_search_->setPlaceholderText("Поиск товара…");
    shop_search_->setClearButtonEnabled(true);
    shop_search_->setMinimumWidth(200);
    shop_category_ = new QComboBox(page);
    shop_category_->addItem("Все категории", QString());
    top->addWidget(shop_info_, 1);
    top->addWidget(shop_search_);
    top->addWidget(shop_category_);
    layout->addLayout(top);

    shop_scroll_ = new QScrollArea(page);
    shop_scroll_->setWidgetResizable(true);
    shop_scroll_->setFrameShape(QFrame::NoFrame);
    shop_container_ = new QWidget();
    shop_grid_ = new QGridLayout(shop_container_);
    shop_grid_->setContentsMargins(2, 6, 2, 6);
    shop_grid_->setSpacing(14);
    shop_scroll_->setWidget(shop_container_);
    layout->addWidget(shop_scroll_, 1);

    connect(shop_search_, &QLineEdit::textChanged, this, [this](const QString&) { refresh(); });
    connect(shop_category_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refresh(); });
}

void ShopPage::refresh() {
    const Palette& palette = current_palette();
    const gc::Client& client = *center_.get_client(user_->id());
    const int discount = center_.effective_discount(client);
    shop_info_->setText("Ваша скидка: " + QString::number(discount) + "%  ·  баланс: " + money_text(client.balance()));

    const auto products = center_.products().values();

    // Список категорий для фильтра (пересобирается только при изменении).
    std::set<std::string> categories;
    for (const auto& product : products) {
        categories.insert(product->category());
    }
    if (shop_category_->count() != static_cast<int>(categories.size()) + 1) {
        const QString wanted = shop_category_->currentData().toString();
        shop_category_->blockSignals(true);
        shop_category_->clear();
        shop_category_->addItem("Все категории", QString());
        for (const std::string& category : categories) {
            shop_category_->addItem(qs(category), qs(category));
        }
        const int index = shop_category_->findData(wanted);
        shop_category_->setCurrentIndex(index >= 0 ? index : 0);
        shop_category_->blockSignals(false);
    }
    const QString wanted_category = shop_category_->currentData().toString();
    const QString query = shop_search_->text().trimmed().toLower();
    const int columns = shop_columns();

    // Карточки пересоздаются только при реальных изменениях, чтобы не сбрасывать введённое количество.
    QString signature = QString::number(columns) + "|" + QString::number(discount) + "|" + wanted_category + "|" +
                        query + "|" + palette.accent + "|" + palette.panel;
    for (const auto& product : products) {
        signature += "|" + QString::number(product->id()) + ":" + QString::number(product->price().cents()) + ":" +
                     QString::number(product->stock()) + ":" + qs(product->name());
    }
    if (signature == shop_signature_) {
        return;
    }
    shop_signature_ = signature;
    shop_cols_ = columns;

    while (QLayoutItem* item = shop_grid_->takeAt(0)) {
        if (QWidget* old_card = item->widget()) {
            old_card->hide();
            old_card->deleteLater();  // кнопка этой карточки может быть источником текущего сигнала
        }
        delete item;
    }

    int position = 0;
    for (const auto& product : products) {
        if (!wanted_category.isEmpty() && qs(product->category()) != wanted_category) {
            continue;
        }
        if (!query.isEmpty() && !qs(product->name()).toLower().contains(query)) {
            continue;
        }
        const bool available = product->stock() > 0;
        const gc::Money final_price = product->price() * (1.0 - discount / 100.0);

        auto* card = new QFrame(shop_container_);
        card->setObjectName("card");
        card->setMinimumWidth(190);
        auto* box = new QVBoxLayout(card);
        box->setContentsMargins(16, 14, 16, 14);
        box->setSpacing(6);

        auto* head = new QHBoxLayout();
        auto* icon = new QLabel(card);
        icon->setPixmap(make_icon_pixmap(icon_tag_for_category(product->category()),
                                         QColor(available ? palette.accent : palette.muted), 52));
        icon->setFixedSize(56, 56);
        icon->setAlignment(Qt::AlignCenter);
        icon->setStyleSheet("background-color: " + palette.panel2 + "; border-radius: 14px;");
        head->addWidget(icon);
        head->addStretch();
        head->addWidget(make_stock_badge(product->stock(), card), 0, Qt::AlignTop);
        box->addLayout(head);

        auto* name = new QLabel(qs(product->name()), card);
        name->setWordWrap(true);
        name->setStyleSheet("font-size: 15px; font-weight: bold; background: transparent;");
        box->addWidget(name);
        auto* category = new QLabel(qs(product->category()), card);
        category->setObjectName("muted");
        category->setStyleSheet("background: transparent;");
        box->addWidget(category);

        QString price_html = "<span style='font-size:20px; font-weight:bold; color:" + palette.accent + ";'>" +
                             money_text(final_price) + "</span>";
        if (discount > 0) {
            price_html += " &nbsp;<s style='color:" + palette.muted + ";'>" + money_text(product->price()) + "</s>";
        }
        auto* price = new QLabel(price_html, card);
        price->setStyleSheet("background: transparent;");
        box->addWidget(price);
        box->addStretch();

        auto* buy_row = new QHBoxLayout();
        auto* quantity = new QSpinBox(card);
        quantity->setRange(1, std::max(1, product->stock()));
        quantity->setSuffix(" шт.");
        quantity->setEnabled(available);
        auto* buy = new QPushButton(available ? "Купить" : "Нет в наличии", card);
        buy->setObjectName("accent");
        buy->setEnabled(available);
        buy_row->addWidget(quantity);
        buy_row->addWidget(buy, 1);
        box->addLayout(buy_row);
        const int product_id = product->id();
        connect(buy, &QPushButton::clicked, this,
                [this, product_id, quantity] { on_buy_clicked(product_id, quantity->value()); });

        shop_grid_->addWidget(card, position / columns, position % columns);
        ++position;
    }
    for (int column = 0; column < columns; ++column) {
        shop_grid_->setColumnStretch(column, 1);
    }
    shop_grid_->setRowStretch(position / columns + 1, 1);
    if (position == 0) {
        auto* empty = new QLabel("Ничего не найдено", shop_container_);
        empty->setObjectName("muted");
        empty->setAlignment(Qt::AlignCenter);
        shop_grid_->addWidget(empty, 0, 0, 1, columns);
    }
}

void ShopPage::on_buy_clicked(int product_id, int quantity) {
    run_guarded([this, product_id, quantity] {
        const auto product = center_.products().get(product_id);
        const gc::Money total = center_.buy_product(user_->id(), product_id, quantity, gc::timeutil::now_minutes());
        commit();
        refresh_all();
        QMessageBox::information(this, "Покупка",
                                 qs(product->name()) + " × " + QString::number(quantity) + "\nСписано: " + money_text(total));
    });
}

void ShopPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    // Сетка карточек подстраивается под ширину окна.
    if (shop_grid_ != nullptr && isVisible() && shop_columns() != shop_cols_) {
        refresh();
    }
}

void ShopPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    // После показа страницы ширина области известна точно: подгоняем число колонок.
    QTimer::singleShot(0, this, [this] {
        if (shop_grid_ != nullptr && shop_columns() != shop_cols_) {
            refresh();
        }
    });
}

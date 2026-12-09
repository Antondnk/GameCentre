// Магазин, склад и профиль клиента.
#include "MainWindow.h"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QLineEdit>
#include <QScrollArea>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTableWidget>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

#include "Dialogs.h"
#include "Exceptions.h"
#include "GuiUtils.h"
#include "Icons.h"
#include "Theme.h"
#include "TimeUtils.h"

// ------------------------------------------------------------------ магазин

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

int MainWindow::shop_columns() const {
    const int width = shop_scroll_ != nullptr ? shop_scroll_->viewport()->width() : 900;
    return std::max(1, std::min(5, width / 240));
}

void MainWindow::build_shop_page() {
    auto* page = new QWidget(stack_);
    shop_page_ = page;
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

    connect(shop_search_, &QLineEdit::textChanged, this, [this](const QString&) { refresh_shop(); });
    connect(shop_category_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refresh_shop(); });
    add_page("Магазин и бар", "CART", page);
}

void MainWindow::refresh_shop() {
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

void MainWindow::on_buy_clicked(int product_id, int quantity) {
    run_guarded([this, product_id, quantity] {
        const auto product = center_.products().get(product_id);
        const gc::Money total = center_.buy_product(user_->id(), product_id, quantity, gc::timeutil::now_minutes());
        commit();
        refresh_all();
        QMessageBox::information(this, "Покупка",
                                 qs(product->name()) + " × " + QString::number(quantity) + "\nСписано: " + money_text(total));
    });
}

// ------------------------------------------------------------------ склад

void MainWindow::build_stock_page() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    stock_table_ = make_table(page, {"ID", "Название", "Категория", "Цена", "Остаток"});
    layout->addWidget(stock_table_, 1);

    auto* buttons = new QHBoxLayout();
    auto* add = new QPushButton("+ Новый товар", page);
    add->setObjectName("accent");
    auto* restock = new QPushButton("Пополнить склад", page);
    auto* remove = new QPushButton("Удалить товар", page);
    remove->setObjectName("danger");
    remove->setVisible(is_owner());  // удалять товары может только владелец
    connect(add, &QPushButton::clicked, this, [this] { on_add_product(); });
    connect(restock, &QPushButton::clicked, this, [this] { on_restock_product(); });
    connect(remove, &QPushButton::clicked, this, [this] { on_remove_product(); });
    buttons->addStretch();
    buttons->addWidget(add);
    buttons->addWidget(restock);
    buttons->addWidget(remove);
    layout->addLayout(buttons);
    add_page("Склад и товары", "BOX", page);
}

void MainWindow::refresh_stock() {
    const auto products = center_.products().values();
    const int selected = selected_id(stock_table_);
    stock_table_->setRowCount(static_cast<int>(products.size()));
    for (std::size_t i = 0; i < products.size(); ++i) {
        const auto& product = products[i];
        const int row = static_cast<int>(i);
        set_cell(stock_table_, row, 0, QString::number(product->id()));
        set_cell(stock_table_, row, 1, qs(product->name()));
        set_cell(stock_table_, row, 2, qs(product->category()));
        set_cell(stock_table_, row, 3, money_text(product->price()));
        set_cell(stock_table_, row, 4, QString::number(product->stock()));
        if (product->id() == selected) {
            stock_table_->selectRow(row);
        }
    }
}

void MainWindow::on_add_product() {
    run_guarded([this] {
        ProductDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        center_.add_product(dialog.name(), dialog.category(), dialog.price(), dialog.stock());
        note(qs("Добавлен товар: " + dialog.name()));
        commit();
        refresh_all();
    });
}

void MainWindow::on_restock_product() {
    run_guarded([this] {
        const int id = selected_id(stock_table_);
        if (id < 0) {
            QMessageBox::information(this, "Склад", "Выберите товар в таблице.");
            return;
        }
        bool ok = false;
        const int quantity = QInputDialog::getInt(this, "Пополнение склада", "Сколько добавить:", 10, 1, 100000, 1, &ok);
        if (!ok) {
            return;
        }
        center_.restock_product(id, quantity);
        note("Пополнен склад: товар #" + QString::number(id) + " +" + QString::number(quantity));
        commit();
        refresh_all();
    });
}

void MainWindow::on_remove_product() {
    run_guarded([this] {
        const int id = selected_id(stock_table_);
        if (id < 0) {
            QMessageBox::information(this, "Склад", "Выберите товар в таблице.");
            return;
        }
        if (QMessageBox::question(this, "Удаление", "Удалить выбранный товар?") != QMessageBox::Yes) {
            return;
        }
        center_.remove_product(id);
        note("Удалён товар #" + QString::number(id));
        commit();
        refresh_all();
    });
}

// ------------------------------------------------------------------ профиль

void MainWindow::build_profile_page() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    layout->addWidget(make_section_title("Программа лояльности", page));
    profile_progress_ = new QProgressBar(page);
    profile_progress_->setRange(0, 100);
    layout->addWidget(profile_progress_);
    profile_next_ = new QLabel(page);
    profile_next_->setObjectName("muted");
    layout->addWidget(profile_next_);

    layout->addWidget(make_section_title("Мои операции", page));
    history_table_ = make_table(page, {"Время", "Тип", "Категория", "Сумма", "Описание"});
    layout->addWidget(history_table_, 1);
    add_page("Мой профиль", "STAR", page);
}

void MainWindow::refresh_profile() {
    const gc::LoyaltyLevel level = center_.loyalty_level(user_->id());
    if (level.next_threshold.cents() > 0) {
        const double percent = 100.0 * static_cast<double>(level.spent.cents()) /
                               static_cast<double>(level.next_threshold.cents());
        profile_progress_->setValue(std::min(100, static_cast<int>(percent)));
        profile_progress_->setFormat(qs(level.name) + " · скидка " + QString::number(level.discount_percent) + "%  (%p%)");
        profile_next_->setText("Потрачено " + money_text(level.spent) + " из " + money_text(level.next_threshold) +
                               " до уровня «" + qs(level.next_name) + "»");
    } else {
        profile_progress_->setValue(100);
        profile_progress_->setFormat(qs(level.name) + " · скидка " + QString::number(level.discount_percent) + "% (максимум)");
        profile_next_->setText("Потрачено " + money_text(level.spent) + ". Вы достигли максимального уровня!");
    }

    std::vector<std::shared_ptr<gc::Transaction>> mine;
    for (const auto& entry : center_.transactions().entries().values()) {
        if (entry->client_id() == user_->id()) {
            mine.push_back(entry);
        }
    }
    std::reverse(mine.begin(), mine.end());
    history_table_->setRowCount(static_cast<int>(mine.size()));
    for (std::size_t i = 0; i < mine.size(); ++i) {
        const int row = static_cast<int>(i);
        set_cell(history_table_, row, 0, qs(gc::timeutil::format_datetime(mine[i]->timestamp())));
        set_cell(history_table_, row, 1, qs(gc::to_string(mine[i]->type())));
        set_cell(history_table_, row, 2, qs(mine[i]->category()));
        set_cell(history_table_, row, 3, money_text(mine[i]->amount()));
        set_cell(history_table_, row, 4, qs(mine[i]->description()));
    }
}

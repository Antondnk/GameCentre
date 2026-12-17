#include "BasePage.h"

#include <QTableWidget>

BasePage::BasePage(AppContext& ctx, QWidget* parent)
    : QWidget(parent), ctx_(ctx), center_(ctx.center), user_(ctx.user) {}

int BasePage::selected_id(QTableWidget* table) {
    const int row = table->currentRow();
    if (row < 0 || table->item(row, 0) == nullptr) {
        return -1;
    }
    return table->item(row, 0)->text().toInt();
}

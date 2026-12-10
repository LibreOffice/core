/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <QtInstanceTreeView.hxx>
#include <QtInstanceTreeView.moc>
#include <QtTreeViewItemDelegate.hxx>

#include <vcl/qt/QtUtils.hxx>

#include <QtWidgets/QHeaderView>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QToolTip>

// Property used to store the supported roles for each of the columns
const char* const PROPERTY_COLUMN_ROLES = "column-roles";

QtInstanceTreeView::QtInstanceTreeView(QTreeView* pTreeView)
    : QtInstanceItemView(pTreeView, *pTreeView->model())
    , m_pTreeView(pTreeView)
{
    assert(m_pTreeView);

    m_pModel = qobject_cast<QtTreeViewModel*>(m_pTreeView->model());
    assert(m_pModel && "tree view doesn't have expected QSortFilterProxyModel set");

    m_pSourceModel = qobject_cast<QStandardItemModel*>(m_pModel->sourceModel());
    assert(m_pSourceModel && "proxy model doesn't have expected source model");

    m_pColumnRoles = columnRoles(*pTreeView);
    assert(m_pColumnRoles.size() == m_pModel->columnCount() && "column count doesn't match");

    connect(m_pModel, &QSortFilterProxyModel::dataChanged, this,
            &QtInstanceTreeView::handleDataChanged);
    connect(m_pTreeView, &QTreeView::collapsed, this, &QtInstanceTreeView::signalCollapsing);
    connect(m_pTreeView, &QTreeView::expanded, this, &QtInstanceTreeView::signalExpanding);

    if (QScrollBar* pVerticalScrollBar = m_pTreeView->verticalScrollBar())
    {
        connect(pVerticalScrollBar, &QScrollBar::valueChanged, this,
                &QtInstanceTreeView::signalVisibleRangeChanged);
    }

    assert(m_pTreeView->viewport());
    m_pTreeView->viewport()->installEventFilter(this);

    assert(m_pTreeView->header() && m_pTreeView->header()->viewport());
    m_pTreeView->header()->viewport()->installEventFilter(this);

    QtTreeViewItemDelegate* pDelegate = new QtTreeViewItemDelegate(
        m_pTreeView, [this](const QModelIndex& rIndex) { return signalEditingStarted(rIndex); },
        [this](const QModelIndex& rIndex, const QString& rNewText)
        { return signalEditingDone(rIndex, rNewText); });
    m_pTreeView->setItemDelegate(pDelegate);
}

void QtInstanceTreeView::do_insert(const weld::TreeIter* pParent, int nPos, const OUString* pStr,
                                   const OUString* pId, const OUString* pIconName,
                                   VirtualDevice* pImageSurface, bool bChildrenOnDemand,
                                   weld::TreeIter* pRet)
{
    SolarMutexGuard g;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QPersistentModelIndex aParentIndex
                = pParent ? static_cast<const QtInstanceTreeIter*>(pParent)->modelIndex()
                          : QPersistentModelIndex();

            if (nPos == -1)
                nPos = m_pModel->rowCount(aParentIndex);
            m_pModel->insertRow(nPos, aParentIndex);

            // ensure parent has same column count as top-level
            if (aParentIndex.isValid() && m_pModel->columnCount(aParentIndex) == 0)
                m_pModel->insertColumns(0, m_pModel->columnCount(), aParentIndex);

            const QPersistentModelIndex aIndex = modelIndex(nPos, 0, aParentIndex);
            QStandardItem* pItem = itemFromIndex(aIndex);
            if (pStr)
                set_text(treeIter(nPos, aParentIndex), *pStr);
            if (pId)
                pItem->setData(toQString(*pId), ROLE_ID);

            if (pIconName && !pIconName->isEmpty())
                pItem->setIcon(loadQPixmapIcon(*pIconName));
            else if (pImageSurface)
                pItem->setIcon(toQPixmap(*pImageSurface));

            if (bChildrenOnDemand)
                m_pModel->setChildrenOnDemand(aIndex, true);

            if (pRet)
                static_cast<QtInstanceTreeIter*>(pRet)->setModelIndex(aIndex);
        });
}

void QtInstanceTreeView::do_insert_separator(int, const OUString&)
{
    assert(false && "Not implemented yet");
}

void QtInstanceTreeView::enable_toggle_buttons()
{
    assert(m_pModel->rowCount() == 0 && "Must be called before inserting any data");

    m_bExtraToggleButtonsEnabled = true;

    m_pTreeView->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
}

void QtInstanceTreeView::set_toggle_button_type(weld::ColumnToggleType) {}

void QtInstanceTreeView::set_clicks_to_toggle(int) { assert(false && "Not implemented yet"); }

void QtInstanceTreeView::swap(int nPos1, int nPos2)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            QItemSelectionModel& rSelectionModel = getSelectionModel();
            const bool bPos1Selected = rSelectionModel.isRowSelected(nPos1);
            const bool bPos2Selected = rSelectionModel.isRowSelected(nPos2);

            const int nSourceModelPos1 = m_pModel->mapToSource(modelIndex(nPos1)).row();
            const int nSourceModelPos2 = m_pModel->mapToSource(modelIndex(nPos2)).row();

            const int nMin = std::min(nSourceModelPos1, nSourceModelPos2);
            const int nMax = std::max(nSourceModelPos1, nSourceModelPos2);
            QList<QStandardItem*> aMaxRow = m_pSourceModel->takeRow(nMax);
            QList<QStandardItem*> aMinRow = m_pSourceModel->takeRow(nMin);
            m_pSourceModel->insertRow(nMin, aMaxRow);
            m_pSourceModel->insertRow(nMax, aMinRow);

            // restore selection
            if (bPos1Selected)
                select(m_pModel->mapFromSource(m_pSourceModel->index(nSourceModelPos2, 0)).row());
            if (bPos2Selected)
                select(m_pModel->mapFromSource(m_pSourceModel->index(nSourceModelPos1, 0)).row());
        });
}

std::vector<int> QtInstanceTreeView::get_selected_rows() const
{
    SolarMutexGuard g;

    std::vector<int> aSelectedRows;

    GetQtInstance().RunInMainThread(
        [&]
        {
            const QModelIndexList aSelectionIndexes = getSelectionModel().selectedRows();
            for (const QModelIndex& aIndex : aSelectionIndexes)
                aSelectedRows.push_back(aIndex.row());
        });

    return aSelectedRows;
}

void QtInstanceTreeView::do_set_cursor(int nPos) { do_set_cursor(treeIter(nPos)); }

int QtInstanceTreeView::find_text(const OUString& rText) const
{
    SolarMutexGuard g;

    int nIndex = -1;
    GetQtInstance().RunInMainThread(
        [&]
        {
            // search in underlying QStandardItemModel and map index
            const QList<QStandardItem*> aItems = m_pSourceModel->findItems(toQString(rText));
            if (!aItems.empty())
                nIndex = m_pModel->mapFromSource(aItems.at(0)->index()).row();
        });

    return nIndex;
}

int QtInstanceTreeView::find_id(const OUString& rId) const
{
    SolarMutexGuard g;

    int nIndex = -1;
    GetQtInstance().RunInMainThread(
        [&]
        {
            for (int i = 0; i < m_pModel->rowCount(); i++)
            {
                if (get_id(i) == rId)
                {
                    nIndex = i;
                    return;
                }
            }
        });

    return nIndex;
}

void QtInstanceTreeView::copy_iterator(const weld::TreeIter& rSource, weld::TreeIter& rDest) const
{
    const QPersistentModelIndex& rModelIndex
        = static_cast<const QtInstanceTreeIter&>(rSource).modelIndex();
    static_cast<QtInstanceTreeIter&>(rDest).setModelIndex(rModelIndex);
}

bool QtInstanceTreeView::iter_previous_sibling(weld::TreeIter& rIter) const
{
    QtInstanceTreeIter& rQtIter = static_cast<QtInstanceTreeIter&>(rIter);
    const QPersistentModelIndex& rIndex = rQtIter.modelIndex();
    const QModelIndex aSiblingIndex = m_pModel->sibling(rIndex.row() - 1, 0, rIndex);
    if (!aSiblingIndex.isValid())
        return false;

    rQtIter.setModelIndex(aSiblingIndex);
    return true;
}

bool QtInstanceTreeView::do_iter_children(weld::TreeIter& rIter) const
{
    QtInstanceTreeIter& rQtIter = static_cast<QtInstanceTreeIter&>(rIter);
    const QModelIndex aChildIndex = m_pModel->index(0, 0, rQtIter.modelIndex());
    if (!aChildIndex.isValid())
        return false;

    rQtIter.setModelIndex(aChildIndex);
    return true;
}

bool QtInstanceTreeView::iter_parent(weld::TreeIter& rIter) const
{
    QtInstanceTreeIter& rQtIter = static_cast<QtInstanceTreeIter&>(rIter);
    const QModelIndex aParentIndex = rQtIter.modelIndex().parent();
    if (!aParentIndex.isValid())
        return false;

    rQtIter.setModelIndex(aParentIndex);
    return true;
}

int QtInstanceTreeView::get_iter_depth(const weld::TreeIter& rIter) const
{
    const QtInstanceTreeIter& rQtIter = static_cast<const QtInstanceTreeIter&>(rIter);
    int nDepth = 0;
    QModelIndex aParentIndex = rQtIter.modelIndex().parent();
    while (aParentIndex.isValid())
    {
        nDepth++;
        aParentIndex = aParentIndex.parent();
    }

    return nDepth;
}

int QtInstanceTreeView::do_iter_n_children(const weld::TreeIter& rIter) const
{
    const QtInstanceTreeIter& rQtIter = static_cast<const QtInstanceTreeIter&>(rIter);
    return m_pModel->rowCount(rQtIter.modelIndex());
}

void QtInstanceTreeView::set_extra_row_indent(const weld::TreeIter&, int)
{
    assert(false && "Not implemented yet");
}

void QtInstanceTreeView::set_text(const weld::TreeIter& rIter, const OUString& rStr, int nCol)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            const QModelIndex aIndex
                = nCol == -1 ? firstTextColumnModelIndex(rIter) : modelIndex(rIter, nCol);
            m_pModel->setData(aIndex, toQString(rStr));
        });
}

void QtInstanceTreeView::set_sensitive(const weld::TreeIter& rIter, bool bSensitive, int nCol)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            // column index -1 means "all columns"
            if (nCol == -1)
            {
                for (int i = 0; i < m_pModel->columnCount(); ++i)
                    set_sensitive(rIter, bSensitive, i);
                return;
            }

            QStandardItem* pItem = itemFromIndex(modelIndex(rIter, nCol));
            if (pItem)
            {
                if (bSensitive)
                    pItem->setFlags(pItem->flags() | Qt::ItemIsEnabled);
                else
                    pItem->setFlags(pItem->flags() & ~Qt::ItemIsEnabled);
            }
        });
}

bool QtInstanceTreeView::get_sensitive(const weld::TreeIter& rIter, int nCol) const
{
    SolarMutexGuard g;

    bool bSensitive = false;
    GetQtInstance().RunInMainThread(
        [&]
        {
            QStandardItem* pItem = itemFromIndex(modelIndex(rIter, nCol));
            if (pItem)
                bSensitive = pItem->flags() & Qt::ItemIsEnabled;
        });

    return bSensitive;
}

void QtInstanceTreeView::setTextEmphasis(const QModelIndex& rIndex, bool bOn)
{
    assert(GetQtInstance().IsMainThread());

    QFont aFont = m_pTreeView->font();
    const QVariant aFontData = m_pModel->data(rIndex, Qt::FontRole);
    if (aFontData.canConvert<QFont>())
        aFont = aFontData.value<QFont>();
    aFont.setBold(bOn);
    m_pModel->setData(rIndex, aFont, Qt::FontRole);
}

void QtInstanceTreeView::set_text_emphasis(const weld::TreeIter& rIter, bool bOn, int nCol)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            // column index -1 means "all columns"
            if (nCol == -1)
            {
                for (int i = 0; i < m_pModel->columnCount(); ++i)
                    setTextEmphasis(modelIndex(rIter, i), bOn);
                return;
            }

            setTextEmphasis(modelIndex(rIter, nCol), bOn);
        });
}

bool QtInstanceTreeView::get_text_emphasis(const weld::TreeIter& rIter, int nCol) const
{
    SolarMutexGuard g;

    bool bEmphasis = false;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QVariant aFontData = m_pModel->data(modelIndex(rIter, nCol), Qt::FontRole);
            bEmphasis = aFontData.canConvert<bool>() && aFontData.toBool();
        });

    return bEmphasis;
}

void QtInstanceTreeView::set_text_align(const weld::TreeIter& rIter, TxtAlign eAlign, int nCol)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            QStandardItem* pItem = itemFromIndex(modelIndex(rIter, nCol));
            if (pItem)
                pItem->setTextAlignment(toQtAlignment(eAlign));
        });
}

void QtInstanceTreeView::do_set_toggle(const weld::TreeIter& rIter, TriState eState, int nCol)
{
    SolarMutexGuard g;

    assert((nCol != 0 || !m_bExtraToggleButtonsEnabled)
           && "Column 0 is already used by \"expander toggle\" using special index -1");

    GetQtInstance().RunInMainThread(
        [&]
        {
            QModelIndex aIndex
                = nCol == -1 ? toggleButtonModelIndex(rIter) : modelIndex(rIter, nCol);
            itemFromIndex(aIndex)->setCheckable(true);
            itemFromIndex(aIndex)->setCheckState(toQtCheckState(eState));
        });
}

TriState QtInstanceTreeView::get_toggle(const weld::TreeIter& rIter, int nCol) const
{
    SolarMutexGuard g;

    assert((nCol != 0 || !m_bExtraToggleButtonsEnabled)
           && "Column 0 is already used by \"expander toggle\" using special index -1");

    TriState eState = TRISTATE_INDET;
    GetQtInstance().RunInMainThread(
        [&]
        {
            QModelIndex aIndex
                = nCol == -1 ? toggleButtonModelIndex(rIter) : modelIndex(rIter, nCol);
            eState = toVclTriState(itemFromIndex(aIndex)->checkState());
        });

    return eState;
}

OUString QtInstanceTreeView::get_text(const weld::TreeIter& rIter, int nCol) const
{
    SolarMutexGuard g;

    OUString sText;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QModelIndex aIndex
                = nCol == -1 ? firstTextColumnModelIndex(rIter) : modelIndex(rIter, nCol);
            const QVariant aData = m_pModel->data(aIndex);
            if (aData.canConvert<QString>())
                sText = toOUString(aData.toString());
        });

    return sText;
}

void QtInstanceTreeView::set_image(const weld::TreeIter& rIter, const OUString& rImage, int nCol)
{
    if (rImage.isEmpty())
        return;

    setImage(rIter, loadQPixmapIcon(rImage), nCol);
}

void QtInstanceTreeView::set_image(const weld::TreeIter& rIter, VirtualDevice& rImage, int nCol)
{
    setImage(rIter, toQPixmap(rImage), nCol);
}

void QtInstanceTreeView::set_image(const weld::TreeIter& rIter,
                                   const css::uno::Reference<css::graphic::XGraphic>& rImage,
                                   int nCol)
{
    setImage(rIter, toQPixmap(rImage), nCol);
}

void QtInstanceTreeView::set_font_color(const weld::TreeIter& rIter, const Color& rColor)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            for (int nCol = 0; nCol < m_pModel->columnCount(); nCol++)
            {
                QModelIndex aIndex = modelIndex(rIter, nCol);
                m_pModel->setData(aIndex, QBrush(toQColor(rColor)), Qt::ForegroundRole);
            }
        });
}

void QtInstanceTreeView::do_scroll_to_row(const weld::TreeIter& rIter)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] { m_pTreeView->scrollTo(modelIndex(rIter)); });
}

bool QtInstanceTreeView::is_selected(const weld::TreeIter& rIter) const
{
    SolarMutexGuard g;

    bool bSelected = false;
    GetQtInstance().RunInMainThread(
        [&] { bSelected = getSelectionModel().isSelected(modelIndex(rIter)); });

    return bSelected;
}

void QtInstanceTreeView::move_subtree(weld::TreeIter&, const weld::TreeIter*, int)
{
    assert(false && "Not implemented yet");
}

void QtInstanceTreeView::all_foreach(const std::function<bool(weld::TreeIter&)>& func)
{
    QtInstanceTreeIter aIter = treeIter(QModelIndex());
    if (get_iter_first(aIter))
    {
        do
        {
            if (func(aIter))
                return;
        } while (iter_next(aIter));
    }
}

void QtInstanceTreeView::visible_foreach(const std::function<bool(weld::TreeIter&)>& func)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            const QModelIndex aFirstVisibleIndex = m_pTreeView->indexAt(QPoint(0, 0));
            if (!aFirstVisibleIndex.isValid())
                return;

            const int nViewportHeight = m_pTreeView->viewport()->height();
            QtInstanceTreeIter aIter = treeIter(aFirstVisibleIndex);
            QRect aEntryRect = m_pTreeView->visualRect(aIter.modelIndex());
            while (aEntryRect.isValid() && aEntryRect.y() < nViewportHeight)
            {
                if (func(aIter))
                    return;

                if (!iter_next(aIter))
                    return;

                aEntryRect = m_pTreeView->visualRect(aIter.modelIndex());
            }
        });
}

void QtInstanceTreeView::bulk_insert_for_each(
    int nSourceCount, const std::function<void(weld::TreeIter&, int nSourceIndex)>& func,
    const weld::TreeIter* pParent, const std::vector<int>* pFixedWidths, bool, bool)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            // clear existing children
            const QModelIndex aParentIndex = pParent ? modelIndex(*pParent) : QModelIndex();
            const int nRows = m_pModel->rowCount(aParentIndex);
            if (nRows > 0)
                m_pModel->removeRows(0, nRows, aParentIndex);

            // insert new rows
            m_pModel->insertRows(0, nSourceCount, aParentIndex);

            // call function for each row
            for (int nRow = 0; nRow < nSourceCount; nRow++)
            {
                QtInstanceTreeIter aIter = treeIter(nRow, aParentIndex);
                func(aIter, nRow);
            }

            // set column widths
            if (pFixedWidths)
                set_column_fixed_widths(*pFixedWidths);
        });
}

bool QtInstanceTreeView::get_row_expanded(const weld::TreeIter& rIter) const
{
    SolarMutexGuard g;

    bool bExpanded = false;
    GetQtInstance().RunInMainThread([&]
                                    { bExpanded = m_pTreeView->isExpanded(modelIndex(rIter)); });

    return bExpanded;
}

void QtInstanceTreeView::expand_row(const weld::TreeIter& rIter)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] { m_pTreeView->expand(modelIndex(rIter)); });
}

void QtInstanceTreeView::collapse_row(const weld::TreeIter& rIter)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] { m_pTreeView->collapse(modelIndex(rIter)); });
}

void QtInstanceTreeView::do_set_children_on_demand(const weld::TreeIter& rIter,
                                                   bool bChildrenOnDemand)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&] { m_pModel->setChildrenOnDemand(modelIndex(rIter), bChildrenOnDemand); });
}

bool QtInstanceTreeView::get_children_on_demand(const weld::TreeIter& rIter) const
{
    SolarMutexGuard g;

    bool bChildrenOnDemand = false;
    GetQtInstance().RunInMainThread(
        [&] { bChildrenOnDemand = m_pModel->getChildrenOnDemand(modelIndex(rIter)); });

    return bChildrenOnDemand;
}

void QtInstanceTreeView::set_show_expanders(bool) { assert(false && "Not implemented yet"); }

void QtInstanceTreeView::start_editing(const weld::TreeIter& rEntry)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            // edit item in first editable column
            const std::vector<int> aEditableColumns = m_pModel->editableColumns();
            assert(!aEditableColumns.empty() && "No editable column");
            const int nColumnIndex = aEditableColumns.front();
            const QModelIndex aIndex = modelIndex(rEntry, nColumnIndex);
            m_pTreeView->setCurrentIndex(aIndex);
            m_pTreeView->edit(aIndex);
        });
}

void QtInstanceTreeView::end_editing()
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            QtTreeViewItemDelegate* pDelegate
                = qobject_cast<QtTreeViewItemDelegate*>(m_pTreeView->itemDelegate());
            assert(pDelegate);
            pDelegate->endEditing();
        });
}

void QtInstanceTreeView::enable_drag_source(rtl::Reference<TransferDataContainer>&, sal_uInt8)
{
    assert(false && "Not implemented yet");
}

int QtInstanceTreeView::n_children() const
{
    SolarMutexGuard g;

    int nChildCount = 0;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QModelIndex aRootIndex
                = m_pModel->mapFromSource(m_pSourceModel->invisibleRootItem()->index());
            nChildCount = m_pModel->rowCount(aRootIndex);
        });
    return nChildCount;
}

void QtInstanceTreeView::make_sorted()
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            m_pTreeView->setSortingEnabled(true);
            // sort by first column
            m_pModel->sort(0);
        });
}

void QtInstanceTreeView::make_unsorted()
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            m_pTreeView->setSortingEnabled(false);
            m_pModel->sort(-1);
        });
}

bool QtInstanceTreeView::get_sort_order() const
{
    SolarMutexGuard g;

    bool bAscending = true;
    GetQtInstance().RunInMainThread(
        [&]
        {
            bAscending
                = m_pTreeView->isSortingEnabled() && m_pModel->sortOrder() == Qt::AscendingOrder;
        });

    return bAscending;
}

void QtInstanceTreeView::set_sort_order(bool bAscending)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            const Qt::SortOrder eOrder = bAscending ? Qt::AscendingOrder : Qt::DescendingOrder;
            m_pModel->sort(m_pModel->sortColumn(), eOrder);
        });
}

void QtInstanceTreeView::set_sort_indicator(TriState eState, int nColumn)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            switch (eState)
            {
                case TRISTATE_FALSE:
                    m_pTreeView->header()->setSortIndicator(nColumn, Qt::DescendingOrder);
                    break;
                case TRISTATE_TRUE:
                    m_pTreeView->header()->setSortIndicator(nColumn, Qt::AscendingOrder);
                    break;
                case TRISTATE_INDET:
                    if (m_pTreeView->header()->sortIndicatorSection() == nColumn)
                    {
                        // unset sort indicator for all columns/sections
                        m_pTreeView->header()->setSortIndicator(-1, Qt::AscendingOrder);
                    }
                    break;
            }
        });
}

TriState QtInstanceTreeView::get_sort_indicator(int nColumn) const
{
    SolarMutexGuard g;

    TriState eRet = TRISTATE_INDET;
    GetQtInstance().RunInMainThread(
        [&]
        {
            QHeaderView* pHeaderView = m_pTreeView->header();
            assert(pHeaderView);
            if (pHeaderView->sortIndicatorSection() != nColumn)
            {
                eRet = TRISTATE_INDET;
                return;
            }

            eRet = pHeaderView->sortIndicatorOrder() == Qt::SortOrder::AscendingOrder
                       ? TRISTATE_TRUE
                       : TRISTATE_FALSE;
        });

    return eRet;
}

int QtInstanceTreeView::get_sort_column() const
{
    SolarMutexGuard g;

    int nSortColumn = 0;
    GetQtInstance().RunInMainThread([&] { nSortColumn = m_pModel->sortColumn(); });

    return nSortColumn;
}

void QtInstanceTreeView::set_sort_column(int nColumn)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] { m_pModel->sort(nColumn); });
}

int QtInstanceTreeView::get_height_rows(int) const
{
    SAL_WARN("vcl.qt", "QtInstanceTreeView::get_height_rows just returns 0 for now");
    return 0;
}

void QtInstanceTreeView::columns_autosize()
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            for (int i = 0; i < m_pModel->columnCount(); i++)
                m_pTreeView->resizeColumnToContents(i);
        });
}

void QtInstanceTreeView::set_column_fixed_widths(const std::vector<int>& rWidths)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            assert(rWidths.size() <= o3tl::make_unsigned(m_pModel->columnCount()));
            for (size_t i = 0; i < rWidths.size(); ++i)
                m_pTreeView->setColumnWidth(i, rWidths.at(i));
        });
}

void QtInstanceTreeView::set_column_editables(const std::vector<bool>& rEditables)
{
    std::vector<int> aEditableColumns;
    for (size_t i = 0; i < rEditables.size(); i++)
    {
        if (rEditables.at(i))
            aEditableColumns.push_back(i);
    }

    m_pModel->setEditableColumns(aEditableColumns);
}

int QtInstanceTreeView::get_column_width(int nCol) const
{
    SolarMutexGuard g;

    int nWidth = 0;
    GetQtInstance().RunInMainThread([&] { nWidth = m_pTreeView->columnWidth(nCol); });

    return nWidth;
}

void QtInstanceTreeView::set_centered_column(int nCol) { m_pModel->setCenteredColumn(nCol); }

OUString QtInstanceTreeView::get_column_title(int nColumn) const
{
    SolarMutexGuard g;

    OUString sTitle;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QVariant aVariant = m_pModel->headerData(nColumn, Qt::Horizontal);
            assert(aVariant.isValid() && aVariant.canConvert<QString>());
            sTitle = toOUString(aVariant.toString());
        });

    return sTitle;
}

void QtInstanceTreeView::set_column_title(int nColumn, const OUString& rTitle)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&] { m_pModel->setHeaderData(nColumn, Qt::Horizontal, toQString(rTitle)); });
}

bool QtInstanceTreeView::get_column_visible(int nColumn) const
{
    SolarMutexGuard g;

    bool bVisible = false;
    GetQtInstance().RunInMainThread([&] { bVisible = !m_pTreeView->isColumnHidden(nColumn); });

    return bVisible;
}

void QtInstanceTreeView::set_column_visible(int nColumn, const bool bVisible)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] { m_pTreeView->setColumnHidden(nColumn, !bVisible); });
}

void QtInstanceTreeView::set_selection_mode(SelectionMode eMode)
{
    SolarMutexGuard g;
    GetQtInstance().RunInMainThread([&]
                                    { m_pTreeView->setSelectionMode(mapSelectionMode(eMode)); });
}

int QtInstanceTreeView::count_selected_rows() const { return get_selected_rows().size(); }

void QtInstanceTreeView::do_remove_selection()
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            // remove from last to first selected row to ensure indexes remain valid
            QModelIndexList aSelectedIndexes = getSelectionModel().selectedRows();
            std::sort(aSelectedIndexes.begin(), aSelectedIndexes.end(),
                      [this](const QModelIndex& rFirst, const QModelIndex& rSecond)
                      { return iter_compare(treeIter(rFirst), treeIter(rSecond)) == -1; });

            for (auto aIt = aSelectedIndexes.rbegin(); aIt != aSelectedIndexes.rend(); aIt++)
                m_pModel->removeRow(aIt->row(), aIt->parent());
        });
}

bool QtInstanceTreeView::changed_by_hover() const
{
    assert(false && "Not implemented yet");
    return false;
}

void QtInstanceTreeView::vadjustment_set_value(int) { assert(false && "Not implemented yet"); }

int QtInstanceTreeView::vadjustment_get_value() const
{
    assert(false && "Not implemented yet");
    return -1;
}

void QtInstanceTreeView::set_column_custom_renderer(int, bool)
{
    assert(false && "Not implemented yet");
}

void QtInstanceTreeView::queue_draw() { assert(false && "Not implemented yet"); }

std::unique_ptr<weld::TreeIter> QtInstanceTreeView::get_dest_row_at_pos(const Point& rPos,
                                                                        bool bDnDMode, bool)
{
    assert(!bDnDMode && "bDndMode and bAutoScroll params not handled yet");
    (void)bDnDMode;

    SolarMutexGuard g;

    std::unique_ptr<weld::TreeIter> pIter;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QModelIndex aIndex = m_pTreeView->indexAt(toQPoint(rPos));
            if (aIndex.isValid())
                pIter = std::make_unique<QtInstanceTreeIter>(*this, aIndex);
        });

    return pIter;
}

void QtInstanceTreeView::unset_drag_dest_row() { assert(false && "Not implemented yet"); }

tools::Rectangle QtInstanceTreeView::get_row_area(const weld::TreeIter& rIter) const
{
    SolarMutexGuard g;

    tools::Rectangle aRowArea;
    GetQtInstance().RunInMainThread(
        [&]
        {
            const QRect aFirstColRect = m_pTreeView->visualRect(modelIndex(rIter));
            const QRect aLastColRect
                = m_pTreeView->visualRect(modelIndex(rIter, m_pModel->columnCount() - 1));
            aRowArea = toRectangle(aFirstColRect.united(aLastColRect));
        });

    return aRowArea;
}

weld::TreeView* QtInstanceTreeView::get_drag_source() const
{
    assert(false && "Not implemented yet");
    return nullptr;
}

QAbstractItemView::SelectionMode QtInstanceTreeView::mapSelectionMode(SelectionMode eMode)
{
    switch (eMode)
    {
        case SelectionMode::NONE:
            return QAbstractItemView::NoSelection;
        case SelectionMode::Single:
            return QAbstractItemView::SingleSelection;
        case SelectionMode::Range:
            return QAbstractItemView::ContiguousSelection;
        case SelectionMode::Multiple:
            return QAbstractItemView::ExtendedSelection;
        default:
            assert(false && "unhandled selection mode");
            return QAbstractItemView::SingleSelection;
    }
}

bool QtInstanceTreeView::signalEditingStarted(const QModelIndex& rIndex)
{
    SolarMutexGuard g;

    return signal_editing_started(treeIter(rIndex));
}

bool QtInstanceTreeView::signalEditingDone(const QModelIndex& rIndex, const QString& rNewText)
{
    SolarMutexGuard g;

    return signal_editing_done({ treeIter(rIndex), rIndex.column(), toOUString(rNewText) });
}

QList<QList<Qt::ItemDataRole>> QtInstanceTreeView::columnRoles(const QTreeView& rTreeView)
{
    QVariant aVariant = rTreeView.property(PROPERTY_COLUMN_ROLES);
    if (aVariant.isValid())
    {
        assert(aVariant.canConvert<QList<QList<Qt::ItemDataRole>>>());
        return aVariant.value<QList<QList<Qt::ItemDataRole>>>();
    }

    return {};
}

void QtInstanceTreeView::setColumnRoles(QTreeView& rTreeView,
                                        const QList<QList<Qt::ItemDataRole>>& rDataRoles)
{
    rTreeView.setProperty(PROPERTY_COLUMN_ROLES, QVariant::fromValue(rDataRoles));
}

bool QtInstanceTreeView::eventFilter(QObject* pObject, QEvent* pEvent)
{
    if (pEvent->type() == QEvent::Resize && pObject == m_pTreeView->viewport())
    {
        handleResizeEvent();
        return false;
    }

    if (pEvent->type() == QEvent::ToolTip && pObject == m_pTreeView->viewport())
        return handleViewPortToolTipEvent(static_cast<QHelpEvent&>(*pEvent));

    if (pObject == m_pTreeView->header()->viewport())
        return handleHeaderViewportEvent(*pEvent);

    return QtInstanceWidget::eventFilter(pObject, pEvent);
}

QStandardItem* QtInstanceTreeView::itemFromIndex(const QModelIndex& rIndex) const
{
    const QModelIndex aSourceIndex = m_pModel->mapToSource(rIndex);
    return m_pSourceModel->itemFromIndex(aSourceIndex);
}

QModelIndex QtInstanceTreeView::toggleButtonModelIndex(const weld::TreeIter& rIter) const
{
    assert(m_bExtraToggleButtonsEnabled && "Special toggle buttons are not enabled");

    const QModelIndex aIndex = modelIndex(rIter);
    // Special toggle buttons are always in the first column
    return m_pModel->index(aIndex.row(), 0, aIndex.parent());
}

QModelIndex QtInstanceTreeView::firstTextColumnModelIndex(const weld::TreeIter& rIter) const
{
    for (qsizetype i = 0; i < m_pColumnRoles.size(); i++)
    {
        if (m_pColumnRoles.at(i).contains(Qt::DisplayRole))
            return modelIndex(rIter, i);
    }

    assert(false && "No text column found");
    return QModelIndex();
}

void QtInstanceTreeView::setImage(const weld::TreeIter& rIter, const QPixmap& rPixmap, int nCol)
{
    // set the "expander image" for the Qt::DecorationRole in the first column
    // It can still contain additional data (like text) for other roles, but not
    // another image. If that turns out to be problematic, another solution needs
    // to be found.
    if (nCol == -1)
        nCol = 0;

    SolarMutexGuard g;

    GetQtInstance().RunInMainThread(
        [&]
        {
            QModelIndex aIndex = modelIndex(rIter, nCol);
            m_pModel->setData(aIndex, rPixmap, Qt::DecorationRole);
        });
}

bool QtInstanceTreeView::handleHeaderViewportEvent(const QEvent& rEvent)
{
    if (rEvent.type() != QEvent::MouseButtonRelease)
        return false;

    const QMouseEvent& rMouseEvent = static_cast<const QMouseEvent&>(rEvent);
    if (rMouseEvent.button() != Qt::MouseButton::LeftButton)
        return false;

    const int nColumnIndex = m_pTreeView->header()->logicalIndexAt(rMouseEvent.pos());
    if (nColumnIndex < 0)
        return false;

    SolarMutexGuard g;
    signal_column_header_clicked(nColumnIndex);
    return true;
}

bool QtInstanceTreeView::handleViewPortToolTipEvent(const QHelpEvent& rHelpEvent)
{
    QModelIndex aIndex = m_pTreeView->indexAt(rHelpEvent.pos());
    if (!aIndex.isValid())
        return false;

    SolarMutexGuard g;
    const QtInstanceTreeIter aIter = treeIter(aIndex);
    const OUString sToolTip = signal_query_tooltip(aIter);
    if (sToolTip.isEmpty())
        return false;

    QToolTip::showText(rHelpEvent.globalPos(), toRichTextTooltip(sToolTip), m_pTreeView,
                       m_pTreeView->visualRect(aIndex));
    return true;
}

void QtInstanceTreeView::handleDataChanged(const QModelIndex& rTopLeft,
                                           const QModelIndex& rBottomRight,
                                           const QVector<int>& rRoles)
{
    SolarMutexGuard g;

    // only notify about check state changes
    if (!rRoles.contains(Qt::CheckStateRole))
        return;

    assert(rTopLeft == rBottomRight && "Case of multiple changes not implemented yet");
    (void)rBottomRight;

    int nColIndex = rTopLeft.column();
    if (m_bExtraToggleButtonsEnabled && nColIndex == 0)
        // use special index of -1 for the "expander toggle"
        nColIndex = -1;

    signal_toggled(iter_col(treeIter(rTopLeft), nColIndex));
}

void QtInstanceTreeView::signalCollapsing(const QModelIndex& rIndex)
{
    SolarMutexGuard g;

    signal_collapsing(treeIter(rIndex));
}

void QtInstanceTreeView::signalExpanding(const QModelIndex& rIndex)
{
    SolarMutexGuard g;

    signal_expanding(treeIter(rIndex));
}

void QtInstanceTreeView::signalVisibleRangeChanged()
{
    SolarMutexGuard g;

    signal_visible_range_changed();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */

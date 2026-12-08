/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <QtBuilder.hxx>
#include <QtDoubleSpinBox.hxx>
#include <QtExpander.hxx>
#include <QtInstanceMenu.hxx>
#include <QtInstanceMenuButton.hxx>
#include <QtInstanceMessageDialog.hxx>
#include <QtInstanceNotebook.hxx>
#include <QtInstanceTreeView.hxx>
#include <QtHyperlinkLabel.hxx>
#include <QtTreeViewModel.hxx>

#include <vcl/qt/QtUtils.hxx>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QtGui/QActionGroup>
#endif
#include <QtGui/QStandardItemModel>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QtWidgets/QActionGroup>
#endif
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QCalendarWidget>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QLayout>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QWizard>

namespace
{
QString convertAccelerator(const OUString& rText)
{
    // preserve literal '&'s and use '&' instead of '_' for the accelerator
    return toQString(rText.replaceAll("&", "&&").replace('_', '&'));
}
}

const char* const PROPERTY_ALIGNMENT = "property-alignment";

QtBuilder::QtBuilder(QWidget* pParent, std::u16string_view sUIRoot, const OUString& rUIFile)
    : WidgetBuilder(sUIRoot, rUIFile, false)
{
    SolarMutexGuard g;

    GetQtInstance().RunInMainThread([&] {
        processUIFile(pParent);

        // tweak widget hierarchy (remove unnecessary parent widgets)
        for (const std::pair<QWidget*, QWidget*>& rPair : m_aWidgetReplacements)
            replaceWidget(rPair.first, rPair.second);
    });
}

QtBuilder::~QtBuilder() {}

QWidget* QtBuilder::get_by_name(const OUString& rId)
{
    auto aIt = m_aWidgets.find(rId);
    if (aIt != m_aWidgets.end())
        return aIt->second;

    return nullptr;
}

OUString QtBuilder::getDialogId()
{
    for (const std::pair<const OUString, QWidget*>& rEntry : m_aWidgets)
        if (qobject_cast<QDialog*>(rEntry.second))
            return rEntry.first;

    return OUString();
}

void QtBuilder::insertComboBoxOrListBoxItems(QObject* pObject,
                                             const std::vector<ComboBoxTextItem>& rItems,
                                             sal_Int32 nActiveIndex)
{
    if (QComboBox* pComboBox = qobject_cast<QComboBox*>(pObject))
    {
        for (const ComboBoxTextItem& rItem : rItems)
        {
            QVariant aUserData;
            if (!rItem.m_sId.isEmpty())
                aUserData = QVariant::fromValue(toQString(rItem.m_sId));

            pComboBox->addItem(toQString(rItem.m_sItem), aUserData);
        }

        pComboBox->setCurrentIndex(nActiveIndex);
        return;
    }

    assert(false && "list boxes are not supported yet");
}

QObject* QtBuilder::insertObject(QObject* pParent, const OUString& rClass, std::string_view sType,
                                 const OUString& rId, stringmap& rProps, stringmap& rPango,
                                 stringmap&)
{
    // ignore placeholders
    if (rClass.isEmpty())
        return nullptr;

    // nothing to do for this one
    if (rClass == u"GtkTreeSelection")
        return nullptr;

    QWidget* pParentWidget = qobject_cast<QWidget*>(pParent);
    QLayout* pParentLayout = qobject_cast<QLayout*>(pParent);

    QObject* pObject = nullptr;
    // in case a QLayout is created, an additional QWidget parent
    // will also be created because that is needed for QtInstanceContainer
    QWidget* pLayoutParentWidget = nullptr;

    if (rClass == u"GtkMessageDialog")
    {
        QMessageBox* pMessageBox = new QMessageBox(pParentWidget);
        setMessageDialogProperties(*pMessageBox, rProps);
        pObject = pMessageBox;
    }
    else if (rClass == u"GtkAssistant")
    {
        pObject = new QWizard(pParentWidget);
    }
    else if (rClass == u"GtkBox")
    {
        // for a QMessageBox, return the existing layout instead of creating a new one
        if (QMessageBox* pMessageBox = qobject_cast<QMessageBox*>(pParent))
        {
            pObject = pMessageBox->layout();
            assert(pObject && "QMessageBox has no layout");
        }
        else
        {
            QWidget* pBoxParentWidget = pParentWidget;
            // Unless this is the direct GtkBox child of a GtkDialog, create a parent widget
            // that can be used to create a QtInstanceContainer for this box
            if (!qobject_cast<QDialog*>(pParentWidget))
            {
                pLayoutParentWidget = new QWidget(pParentWidget);
                pBoxParentWidget = pLayoutParentWidget;
            }

            const bool bVertical = hasOrientationVertical(rProps);
            if (bVertical)
                pObject = new QVBoxLayout(pBoxParentWidget);
            else
                pObject = new QHBoxLayout(pBoxParentWidget);
        }
    }
    else if (rClass == u"GtkButtonBox")
    {
        QWidget* pTopLevel = windowForObject(pParent);
        if (QMessageBox* pMessageBox = qobject_cast<QMessageBox*>(pTopLevel))
        {
            // for a QMessageBox, return the existing button box instead of creating a new one
            QDialogButtonBox* pButtonBox = QtInstanceDialog::findButtonBox(pMessageBox);
            assert(pButtonBox && "Could not find QMessageBox's button box");
            pObject = pButtonBox;

            // skip adding to layout below, button box is already contained in dialog
            pParentLayout = nullptr;
        }
        else
        {
            QDialogButtonBox* pButtonBox = new QDialogButtonBox(pParentWidget);
            if (hasOrientationVertical(rProps))
                pButtonBox->setOrientation(Qt::Vertical);
            pObject = pButtonBox;
        }
    }
    else if (rClass == u"GtkButton")
    {
        QPushButton* pButton = new QPushButton(pParentWidget);
        setButtonProperties(*pButton, rProps, pParentWidget);
        pObject = pButton;
    }
    else if (rClass == u"GtkCalendar")
    {
        pObject = new QCalendarWidget(pParentWidget);
    }
    else if (rClass == u"GtkCellRendererPixbuf")
    {
        return enableTreeViewColumnDataRole(pParentWidget, Qt::DecorationRole);
    }
    else if (rClass == u"GtkCellRendererText")
    {
        return enableTreeViewColumnDataRole(pParentWidget, Qt::DisplayRole);
    }
    else if (rClass == u"GtkCellRendererToggle")
    {
        return enableTreeViewColumnDataRole(pParentWidget, Qt::CheckStateRole);
    }
    else if (rClass == u"GtkCheckButton")
    {
        QCheckBox* pCheckBox = new QCheckBox(pParentWidget);
        setCheckButtonProperties(*pCheckBox, rProps, pParentWidget);
        pObject = pCheckBox;
    }
    else if (rClass == u"GtkComboBox" || rClass == u"GtkComboBoxText")
    {
        QComboBox* pComboBox = new QComboBox(pParentWidget);
        pComboBox->setEditable(extractEntry(rProps));
        // use a model that supports sorting
        QSortFilterProxyModel* pModel = new QSortFilterProxyModel(pComboBox);
        pModel->setSourceModel(new QStandardItemModel(0, 1, pComboBox));
        pComboBox->setModel(pModel);
        pObject = pComboBox;
    }
    else if (rClass == u"GtkDialog")
    {
        QDialog* pDialog = new QDialog(pParentWidget);
        setDialogProperties(*pDialog, rProps);
        pObject = pDialog;
    }
    else if (rClass == u"GtkDrawingArea")
    {
        pObject = new QLabel(pParentWidget);
    }
    else if (rClass == u"GtkEntry")
    {
        QLineEdit* pLineEdit = new QLineEdit(pParentWidget);
        setEntryProperties(*pLineEdit, rProps);
        pObject = pLineEdit;
    }
    else if (rClass == u"GtkExpander")
    {
        pObject = new QtExpander(pParentWidget);
    }
    else if (rClass == u"GtkFrame")
    {
        pObject = new QGroupBox(pParentWidget);
    }
    else if (rClass == u"GtkGrid")
    {
        pLayoutParentWidget = new QWidget(pParentWidget);
        QGridLayout* pGridLayout = new QGridLayout(pLayoutParentWidget);
        setGridLayoutProperties(*pGridLayout, rProps);
        pObject = pGridLayout;
    }
    else if (rClass == u"GtkIconView")
    {
        QListView* pListView = new QListView(pParentWidget);
        pListView->setModel(new QStandardItemModel(pListView));
        pListView->setViewMode(QListView::IconMode);
        pListView->setResizeMode(QListView::Adjust);
        pListView->setMovement(QListView::Static);
        setItemViewProperties(*pListView, rProps);
        pObject = pListView;
    }
    else if (rClass == u"GtkImage")
    {
        QLabel* pLabel = new QLabel(pParentWidget);
        const OUString sIconName = extractIconName(rProps);
        if (!sIconName.isEmpty())
            pLabel->setPixmap(loadQPixmapIcon(sIconName));
        pObject = pLabel;
    }
    else if (rClass == u"GtkLabel")
    {
        QLabel* pLabel = new QLabel(pParentWidget);
        pLabel->setTextFormat(Qt::TextFormat::PlainText);
        setLabelProperties(*pLabel, rProps, rPango);
        extractMnemonicWidget(rId, rProps);
        pObject = pLabel;
    }
    else if (rClass == u"GtkLevelBar" || rClass == u"GtkProgressBar")
    {
        QProgressBar* pProgressBar = new QProgressBar(pParentWidget);
        // don't show text (progress in percent) by default
        pProgressBar->setTextVisible(false);
        pObject = pProgressBar;
    }
    else if (rClass == u"GtkLinkButton")
    {
        QtHyperlinkLabel* pLabel = new QtHyperlinkLabel(pParentWidget);
        if (rProps.contains(u"label"_ustr))
            pLabel->setDisplayText(toQString(rProps[u"label"_ustr]));
        if (rProps.contains(u"uri"_ustr))
            pLabel->setUri(toQString(rProps[u"uri"_ustr]));

        pObject = pLabel;
    }
    else if (rClass == u"GtkMenuButton")
    {
        QToolButton* pMenuButton = new QToolButton(pParentWidget);
        setMenuButtonProperties(*pMenuButton, rProps, pParentWidget);
        pObject = pMenuButton;
    }
    else if (rClass == u"GtkNotebook")
    {
        pObject = new QTabWidget(pParentWidget);
    }
    else if (rClass == u"GtkPaned")
    {
        pObject = new QSplitter(pParentWidget);
    }
    else if (rClass == u"GtkPopover")
    {
        QWidget* pWidget = new QWidget(pParentWidget, Qt::Popup);
        pWidget->setLayout(new QVBoxLayout);
        pObject = pWidget;
    }
    else if (rClass == u"GtkRadioButton")
    {
        QRadioButton* pRadioButton = new QRadioButton(pParentWidget);
        // apply GtkCheckButton properties because GtkRadioButton subclasses GtkCheckButton in GTK 3
        setCheckButtonProperties(*pRadioButton, rProps, pParentWidget);
        extractRadioButtonGroup(rId, rProps);
        pObject = pRadioButton;
    }
    else if (rClass == u"GtkScale")
    {
        QSlider* pSlider = new QSlider(pParentWidget);
        setScaleProperties(*pSlider, rProps);
        pObject = pSlider;
    }
    else if (rClass == u"GtkScrollbar")
    {
        pObject = new QScrollBar(pParentWidget);
    }
    else if (rClass == u"GtkScrolledWindow")
    {
        QScrollArea* pScrollArea = new QScrollArea(pParentWidget);
        pScrollArea->setWidgetResizable(true);
        pObject = pScrollArea;
    }
    else if (rClass == u"GtkSeparator")
    {
        const bool bVertical = hasOrientationVertical(rProps);
        QFrame* pFrame = new QFrame(pParentWidget);
        pFrame->setFrameShape(bVertical ? QFrame::VLine : QFrame::HLine);
        pObject = pFrame;
    }
    else if (rClass == u"GtkSeparatorToolItem")
    {
        QToolBar* pToolBar = qobject_cast<QToolBar*>(pParentWidget);
        assert(pToolBar && "GtkSeparatorToolItem doesn't have a toolbar parent");
        pToolBar->addSeparator();
    }
    else if (rClass == u"GtkSpinButton")
    {
        QtDoubleSpinBox* pSpinBox = new QtDoubleSpinBox(pParentWidget);
        setSpinButtonProperties(*pSpinBox, rProps);
        pObject = pSpinBox;
    }
    else if (rClass == u"GtkSpinner")
    {
        // use a QProgressBar in undetermined state (i.e. with range [0, 0])
        QProgressBar* pProgressBar = new QProgressBar(pParentWidget);
        pProgressBar->setRange(0, 0);
        pObject = pProgressBar;
    }
    else if (rClass == u"GtkTextView")
    {
        QPlainTextEdit* pTextEdit = new QPlainTextEdit(pParentWidget);
        setTextViewProperties(*pTextEdit, rProps);
        pObject = pTextEdit;
    }
    else if (rClass == u"GtkToggleButton")
    {
        QToolButton* pButton = new QToolButton(pParentWidget);
        pButton->setCheckable(true);
        setToggleButtonProperties(*pButton, rProps, pParentWidget);
        pObject = pButton;
    }
    else if (rClass == u"GtkToolbar")
    {
        pObject = new QToolBar(pParentWidget);
    }
    else if (rClass == u"GtkMenuToolButton" || rClass == u"GtkRadioToolButton"
             || rClass == u"GtkToggleToolButton" || rClass == u"GtkToolButton")
    {
        QToolButton* pToolButton = new QToolButton(pParentWidget);
        const OUString sIconName = extractIconName(rProps);
        if (!sIconName.isEmpty())
            pToolButton->setIcon(loadQPixmapIcon(sIconName));
        pToolButton->setText(toQString(extractLabel(rProps)));
        pToolButton->setCheckable(rClass == u"GtkRadioToolButton"
                                  || rClass == u"GtkToggleToolButton");

        if (rClass == u"GtkMenuToolButton")
            pToolButton->setPopupMode(QToolButton::MenuButtonPopup);

        if (rClass == u"GtkRadioToolButton")
            extractRadioButtonGroup(rId, rProps);

        pObject = pToolButton;
    }
    else if (rClass == u"GtkTreeView")
    {
        QTreeView* pTreeView = new QTreeView(pParentWidget);
        QtTreeViewModel* pTreeViewModel = new QtTreeViewModel(pTreeView);
        pTreeView->setModel(pTreeViewModel);
        pTreeView->setHeaderHidden(!extractHeadersVisible(rProps));
        pTreeView->setRootIsDecorated(extractShowExpanders(rProps));
        setItemViewProperties(*pTreeView, rProps);
        pObject = pTreeView;
    }
    else if (rClass == u"GtkTreeViewColumn")
    {
        QTreeView* pTreeView = qobject_cast<QTreeView*>(pParentWidget);
        assert(pTreeView && "Tree view column doesn't have a tree view parent");
        QAbstractItemModel* pModel = pTreeView->model();
        assert(pModel && "Tree view doesn't have model set");
        const int nCol = pModel->columnCount();
        pModel->insertColumn(nCol);
        pModel->setHeaderData(nCol, Qt::Horizontal, toQString(extractTitle(rProps)));

        // add initially empty list of supported roles for the new column that will
        // be extended based on the GtkCellRenderer children of the column
        QList<QList<Qt::ItemDataRole>> aColumnRoles = QtInstanceTreeView::columnRoles(*pTreeView);
        aColumnRoles.push_back({});
        QtInstanceTreeView::setColumnRoles(*pTreeView, aColumnRoles);

        // nothing else to do, return tree view parent for the widget
        return pTreeView;
    }
    else if (rClass == u"GtkViewport")
    {
        // GtkViewport is an adaptor to make GtkWidgets scrollable
        // inside a GtkScrolledWindow; no equivalent needed for widgets
        // inside QScrollArea - just create a simple QWidget
        pObject = new QWidget(pParentWidget);
    }
    else
    {
        SAL_WARN("vcl.qt", "Widget type not supported yet: "
                               << OUStringToOString(rClass, RTL_TEXTENCODING_UTF8));
        assert(false && "Widget type not supported yet");
    }

    QWidget* pWidget = qobject_cast<QWidget*>(pObject);
    if (pWidget)
        setWidgetProperties(*pWidget, rProps);
    else
        pWidget = pLayoutParentWidget;

    if (QSplitter* pSplitterParent = qobject_cast<QSplitter*>(pParentWidget))
    {
        assert(pWidget);
        pSplitterParent->addWidget(pWidget);
        // unset to not create a layout below
        pParentWidget = nullptr;
    }
    else if (QTabWidget* pParentTabWidget = qobject_cast<QTabWidget*>(pParentWidget))
    {
        // remove QTabWidget child widget, set via QTabWidget::addTab instead
        assert(pWidget);
        pWidget->setParent(nullptr);
        // initially, add tab with empty label, QtBuilder::applyTabChildProperties will evaluate actual one
        pParentTabWidget->addTab(pWidget, QStringLiteral());
        // unset pParentWidget to not create a layout below
        pParentWidget = nullptr;
    }
    else if (QToolBar* pParentToolBar = qobject_cast<QToolBar*>(pParentWidget))
    {
        pParentToolBar->addWidget(pWidget);
        // unset pParentWidget to not create a layout below
        pParentWidget = nullptr;
    }
    else if (QtExpander* pExpander = qobject_cast<QtExpander*>(pParentWidget))
    {
        // set the content (not the label) child as the expander's widget
        if (sType != "label")
        {
            pExpander->setContentWidget(pWidget);
            // erase "visible" property, QtExpander shows/hides the widget as needed
            rProps.erase("visible");
        }
    }

    if (pWidget)
    {
        if (!pParentLayout && pParentWidget)
        {
            // if the parent is a widget, use the widget's layout, and ensure it has one set
            pParentLayout = pParentWidget->layout();
            if (!pParentLayout)
                pParentLayout = new QVBoxLayout(pParentWidget);
        }

        // add widget to parent layout if it wasn't added by Qt already
        if (pParentLayout && (pParentLayout->indexOf(pWidget) < 0))
            pParentLayout->addWidget(pWidget);

        setWidgetAlignment(*pWidget, rProps);

        QtInstanceWidget::setHelpId(*pWidget, getHelpRoot() + rId);

        pWidget->setToolTip(toRichTextTooltip(extractTooltipText(rProps)));
        pWidget->setVisible(extractVisible(rProps));

#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        // Set GtkBuilder ID as accessible ID
        pWidget->setAccessibleIdentifier(toQString(rId));
#endif
    }
    else if (QLayout* pLayout = qobject_cast<QLayout*>(pObject))
    {
        setLayoutMargins(*pLayout, rProps);

        // add layout to parent layout
        if (QBoxLayout* pParentBoxLayout = qobject_cast<QBoxLayout*>(pParentLayout))
            pParentBoxLayout->addLayout(pLayout);
        else if (QGridLayout* pParentGridLayout = qobject_cast<QGridLayout*>(pParentLayout))
            pParentGridLayout->addLayout(pLayout, pParentGridLayout->rowCount(), 0);

        setLayoutAlignment(*pLayout, rProps);
    }

    if (pObject)
        pObject->setObjectName(toQString(rId));

    if (pWidget)
        m_aWidgets[rId] = pWidget;

    return pObject;
}

void QtBuilder::tweakInsertedChild(QObject* pParent, QObject* pCurrentChild, std::string_view sType,
                                   std::string_view sInternalChild)
{
    if (sInternalChild == "entry" && qobject_cast<QComboBox*>(pParent))
    {
        // an editable GtkComboBox has an internal GtkEntry child,
        // but QComboBox doesn't need a separate widget for it, so
        // delete it
        deleteObject(pCurrentChild);
    }

    if (sType == "label")
    {
        if (QLabel* pLabel = qobject_cast<QLabel*>(pCurrentChild))
        {
            if (QGroupBox* pGroupBox = qobject_cast<QGroupBox*>(pParent))
            {
                // GtkFrame has a `child-type="label"` child for the GtkFrame label
                // in the GtkBuilder .ui file, s. https://docs.gtk.org/gtk3/class.Frame.html
                // For QGroupBox, the title can be set directly. Therefore, take over the
                // title from the label and delete the separate label widget again
                pGroupBox->setTitle(pLabel->text());
                deleteObject(pLabel);
            }
            else if (QtExpander* pExpander = qobject_cast<QtExpander*>(pParent))
            {
                // GtkExpander has a `child-type="label"` child for the expander label
                // in the GtkBuilder .ui file, s. https://docs.gtk.org/gtk3/class.Expander.html
                // For QtExpander, the (button) text can be set directly. Therefore, take over
                // text from the label and delete the separate label widget again
                pExpander->setText(pLabel->text());
                deleteObject(pLabel);
            }
        }
    }

    if (QScrollArea* pScrollAreaParent = qobject_cast<QScrollArea*>(pParent))
    {
        if (QAbstractScrollArea* pScrollArea = qobject_cast<QAbstractScrollArea*>(pCurrentChild))
        {
            // if the child provides scrolling capabilities itself, it doesn't need
            // another scroll area parent -> mark parent scroll area for removal
            m_aWidgetReplacements.emplace_back(pScrollAreaParent, pScrollArea);
        }
        else
        {
            // set as the scroll area's widget
            QWidget* pCurrentWidget = nullptr;
            if (pCurrentChild->isWidgetType())
                pCurrentWidget = static_cast<QWidget*>(pCurrentChild);
            else
                pCurrentWidget = static_cast<QLayout*>(pCurrentChild)->parentWidget();
            assert(pCurrentWidget);
            pScrollAreaParent->setWidget(pCurrentWidget);
        }
    }

    if (QDialog* pDialog = qobject_cast<QDialog*>(pCurrentChild))
    {
        // no action needed for QMessageBox, where the default button box is used
        // and button click is handled in QtInstanceMessageDialog
        if (!qobject_cast<QMessageBox*>(pDialog))
        {
            if (QDialogButtonBox* pButtonBox = QtInstanceDialog::findButtonBox(pDialog))
            {
                // ensure that button box is the last item in QDialog's layout
                // (that seems to be implicitly the case for GtkDialog in GTK)
                QLayout* pLayout = pDialog->layout();
                assert(pLayout && "dialog has no layout");
                pLayout->removeWidget(pButtonBox);
                pLayout->addWidget(pButtonBox);

                // connect button click handler
                const QList<QAbstractButton*> aButtons = pButtonBox->buttons();
                for (QAbstractButton* pButton : aButtons)
                {
                    assert(pButton);
                    QObject::connect(pButton, &QAbstractButton::clicked, pDialog,
                                     [pDialog, pButton] {
                                         QtInstanceDialog::handleButtonClick(*pDialog, *pButton);
                                     });
                }
            }
        }
    }
}

void QtBuilder::setMnemonicWidget(const OUString& rLabelId, const OUString& rMnemonicWidgetId)
{
    QLabel* pLabel = get<QLabel>(rLabelId);
    QWidget* pBuddy = get_by_name(rMnemonicWidgetId);

    if (!pLabel || !pBuddy)
        return;

    pLabel->setBuddy(pBuddy);
}

void QtBuilder::setRadioButtonGroup(const OUString& rRadioButtonId, const OUString& rRadioGroupId)
{
    // insert all buttons into a button group owned by button whose ID matches the group's
    QAbstractButton* pGroupOwner = get<QAbstractButton>(rRadioGroupId);
    assert(pGroupOwner && "No button with the given group name");

    QButtonGroup* pButtonGroup = nullptr;
    static const char* const pPropertyKey = "PROPERTY_BUTTONGROUP";
    QVariant aVariant = pGroupOwner->property(pPropertyKey);
    if (aVariant.canConvert<QButtonGroup*>())
    {
        pButtonGroup = aVariant.value<QButtonGroup*>();
    }
    else
    {
        pButtonGroup = new QButtonGroup(pGroupOwner);
        pButtonGroup->addButton(pGroupOwner);
    }

    QAbstractButton* pRadioButton = get<QAbstractButton>(rRadioButtonId);
    assert(pRadioButton && "No radio button with given ID");
    pButtonGroup->addButton(pRadioButton);

    pGroupOwner->setProperty(pPropertyKey, QVariant::fromValue(pButtonGroup));
}

void QtBuilder::setPriority(QObject*, int) { SAL_WARN("vcl.qt", "Ignoring priority"); }

void QtBuilder::setContext(QObject*, std::vector<vcl::EnumContext::Context>&&)
{
    SAL_WARN("vcl.qt", "Ignoring context");
}

bool QtBuilder::isHorizontalTabControl(QObject* pObject)
{
    QTabWidget* pTabWidget = qobject_cast<QTabWidget*>(pObject);
    if (!pTabWidget)
        return false;

    const QTabWidget::TabPosition ePosition = pTabWidget->tabPosition();
    return ePosition == QTabWidget::TabPosition::North
           || ePosition == QTabWidget::TabPosition::South;
}

QMenu* QtBuilder::createMenu(const OUString& rId)
{
    QMenu* pMenu = new QMenu;
    pMenu->setObjectName(toQString(rId));
    return pMenu;
}

void QtBuilder::setMenuActionGroup(QMenu* pMenu, QAction* pAction, const OUString& rRadioGroupId)
{
    // use QActionGroup owned by and set as property for the QMenu
    QActionGroup* pActionGroup = nullptr;
    const OString sPropertyKey = OUString(u"ACTIONGROUP::"_ustr + rRadioGroupId).toUtf8();
    QVariant aVariant = pMenu->property(sPropertyKey.getStr());
    if (aVariant.isValid())
    {
        assert(aVariant.canConvert<QActionGroup*>());
        pActionGroup = aVariant.value<QActionGroup*>();
    }
    else
    {
        pActionGroup = new QActionGroup(pMenu);
        pMenu->setProperty(sPropertyKey.getStr(), QVariant::fromValue(pActionGroup));
        // insert the menu item which defines the group (whose ID matches the group's ID)
        QAction* pIdAction = pMenu->findChild<QAction*>(toQString(rRadioGroupId));
        assert(pIdAction && "No action with the ID that the group refers to");
        pActionGroup->addAction(pIdAction);
    }

    pActionGroup->addAction(pAction);
}

void QtBuilder::insertMenuObject(QMenu* pParent, QMenu* pSubMenu, const OUString& rClass,
                                 const OUString& rId, stringmap& rProps, stringmap&, accelmap&)
{
    const QString sLabel = convertAccelerator(extractLabel(rProps));
    QAction* pAction = nullptr;
    if (pSubMenu)
    {
        pAction = pParent->addMenu(pSubMenu);
        pAction->setText(sLabel);
    }
    else
    {
        pAction = pParent->addAction(sLabel);
    }
    pAction->setObjectName(toQString(rId));

    const OUString sActionName(extractActionName(rProps));
    QtInstanceMenu::setActionName(*pAction, sActionName);

    if (rClass == u"GtkCheckMenuItem")
    {
        pAction->setCheckable(true);
    }
    else if (rClass == u"GtkMenuItem")
    {
        // nothing else to do
    }
    else if (rClass == u"GtkRadioMenuItem")
    {
        pAction->setCheckable(true);
        const OUString sGroup = extractGroup(rProps);
        if (!sGroup.isEmpty())
            setMenuActionGroup(pParent, pAction, sGroup);
    }
    else if (rClass == u"GtkSeparatorMenuItem")
    {
        pAction->setSeparator(true);
    }
    else
    {
        assert(false && "Not implemented yet");
    }
}

void QtBuilder::applyAtkProperties(QObject* pObject, const stringmap& rProperties, bool)
{
    if (!pObject || !pObject->isWidgetType())
        return;

    QWidget* pWidget = static_cast<QWidget*>(pObject);

    for (auto const & [ rKey, rValue ] : rProperties)
    {
        if (rKey == "AtkObject::accessible-description")
            pWidget->setAccessibleDescription(toQString(rValue));
        else if (rKey == "AtkObject::accessible-name")
            pWidget->setAccessibleName(toQString(rValue));
    }
}

void QtBuilder::applyGridPackingProperties(QWidget* pCurrentChild, QGridLayout& rGrid,
                                           const stringmap& rPackingProperties)
{
    assert(pCurrentChild);

    // properties not set when there's no explicit GtkGrid in the .ui file,
    // like for the QGridLayout that's the (implicit) layout of a QMessageBox
    if (!rPackingProperties.contains(u"left-attach"_ustr)
        || !rPackingProperties.contains(u"top-attach"_ustr))
        return;

    const sal_Int32 nColumn = rPackingProperties.at(u"left-attach"_ustr).toInt32();
    const sal_Int32 nRow = rPackingProperties.at(u"top-attach"_ustr).toInt32();

    auto aWidthIt = rPackingProperties.find(u"width"_ustr);
    sal_Int32 nColumnSpan = (aWidthIt == rPackingProperties.end()) ? 1 : aWidthIt->second.toInt32();

    auto aHeightIt = rPackingProperties.find(u"height"_ustr);
    sal_Int32 nRowSpan = (aHeightIt == rPackingProperties.end()) ? 1 : aHeightIt->second.toInt32();

    // Retrieve any alignment set on the widget
    Qt::Alignment nAlign;
    QVariant aVariant = pCurrentChild->property(PROPERTY_ALIGNMENT);
    if (aVariant.canConvert<Qt::Alignment>())
        nAlign = aVariant.value<Qt::Alignment>();

    rGrid.removeWidget(pCurrentChild);
    rGrid.addWidget(pCurrentChild, nRow, nColumn, nRowSpan, nColumnSpan, nAlign);
}

void QtBuilder::applyPackingProperties(QObject* pCurrentChild, QObject* pParent,
                                       const stringmap& rPackingProperties)
{
    if (!pCurrentChild)
        return;

    QWidget* pWidget = nullptr;
    if (pCurrentChild->isWidgetType())
        pWidget = static_cast<QWidget*>(pCurrentChild);
    else
    {
        QObject* pParentObject = pCurrentChild->parent();
        assert(pParent && "Non-widget (i.e. layout) has no parent");
        if (pParentObject->isWidgetType())
            pWidget = static_cast<QWidget*>(pParentObject);
    }

    if (!pWidget)
        return;

    // check parent's parent, due to extra QWidget parents for layouts
    if (QGridLayout* pGrid = qobject_cast<QGridLayout*>(pParent))
        applyGridPackingProperties(pWidget, *pGrid, rPackingProperties);
    else
        SAL_WARN("vcl.qt",
                 "QtBuilder::applyPackingProperties not yet implemented for Widgets of class "
                     << pWidget->metaObject()->className());
}

void QtBuilder::applyTabChildProperties(QObject* pParent, const std::vector<OUString>& rIds,
                                        std::vector<vcl::EnumContext::Context>&,
                                        stringmap& rProperties, stringmap&)
{
    QTabWidget* pTabWidget = qobject_cast<QTabWidget*>(pParent);
    assert(pTabWidget && "parent must be a QTabWidget");

    // set ID and label for the last inserted tab
    assert(rProperties.contains(u"label"_ustr) && "Tab has no label");
    QtInstanceNotebook::setTabIdAndLabel(*pTabWidget, pTabWidget->count() - 1, rIds.front(),
                                         rProperties.at(u"label"_ustr));
}

static QMessageBox::ButtonRole getButtonRole(int nResponse)
{
    switch (nResponse)
    {
        case RET_OK:
            return QMessageBox::AcceptRole;
        case RET_YES:
            return QMessageBox::YesRole;
        case RET_NO:
            return QMessageBox::NoRole;
        case RET_HELP:
            return QMessageBox::HelpRole;
        case RET_CANCEL:
        case RET_CLOSE:
            return QMessageBox::RejectRole;
        case RET_RESET:
            return QMessageBox::ResetRole;
        default:
            return QMessageBox::NoRole;
    }
}

void QtBuilder::set_response(const OUString& rId, int nResponse)
{
    QPushButton* pPushButton = get<QPushButton>(rId);
    assert(pPushButton);
    pPushButton->setProperty(QtInstanceMessageDialog::PROPERTY_VCL_RESPONSE_CODE, nResponse);
    addButtonToButtonBox(*pPushButton, pPushButton->parentWidget(), getButtonRole(nResponse));
}

void QtBuilder::addButtonToButtonBox(QAbstractButton& rButton, QWidget* pParentWidget,
                                     QMessageBox::ButtonRole nRole)
{
    QDialogButtonBox* pButtonBox = qobject_cast<QDialogButtonBox*>(pParentWidget);

    if (!pButtonBox)
        return;

    // MessageBox buttons must be added via QMessageBox::addButton() to prevent missing
    // buttons in platform-specific message boxes
    if (QMessageBox* pMessageBox = qobject_cast<QMessageBox*>(pParentWidget->window()))
    {
        /* Avoid any implicit buttons; use only our own */
        pMessageBox->setStandardButtons(QMessageBox::NoButton);
        pMessageBox->addButton(&rButton, nRole);
    }
    else
    {
        /* Non-QMessageBox buttons can just be added directly to the parent QDialogButtonBox */
        pButtonBox->addButton(&rButton, static_cast<QDialogButtonBox::ButtonRole>(nRole));
    }
}

void QtBuilder::deleteObject(QObject* pObject)
{
    if (pObject->isWidgetType())
        static_cast<QWidget*>(pObject)->hide();
    pObject->deleteLater();
}

QTreeView* QtBuilder::enableTreeViewColumnDataRole(QWidget* pParentWidget,
                                                   Qt::ItemDataRole eDataRole)
{
    QTreeView* pTreeView = qobject_cast<QTreeView*>(pParentWidget);
    if (!pTreeView)
        return nullptr;

    // Mark support for the new role for the tree view's last inserted column
    // (the GtkCellRenderer is a child object of the GtkTreeViewColumn)
    QList<QList<Qt::ItemDataRole>> aColumnRoles = QtInstanceTreeView::columnRoles(*pTreeView);
    assert(!aColumnRoles.empty() && "Missing list of column data roles");
    assert(!aColumnRoles.back().contains(eDataRole)
           && "Using the same role multiple times in one column is not supported");
    aColumnRoles.back().push_back(eDataRole);
    QtInstanceTreeView::setColumnRoles(*pTreeView, aColumnRoles);

    return pTreeView;
}

void QtBuilder::replaceWidget(QWidget* pOldWidget, QWidget* pNewWidget)
{
    QWidget* pParent = pOldWidget->parentWidget();
    assert(pParent);

    // replace old with new widget and mark old widget for deletion
    if (QLayout* pParentLayout = pParent->layout())
    {
        std::unique_ptr<QLayoutItem> pOldItem(pParentLayout->replaceWidget(pOldWidget, pNewWidget));
    }
    else if (QSplitter* pSplitter = qobject_cast<QSplitter*>(pParent))
    {
        const int nIndex = pSplitter->indexOf(pOldWidget);
        assert(nIndex >= 0 && "old widget not a child of the splitter");
        pSplitter->replaceWidget(nIndex, pNewWidget);
    }
    else
    {
        assert(false && "Unhandled case in replaceWidget - not implemented (yet)");
    }

    deleteObject(pOldWidget);
}

void QtBuilder::setButtonProperties(QAbstractButton& rButton, stringmap& rProps,
                                    QWidget* pParentWidget)
{
    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"image")
        {
            QLabel* pImageLabel = get<QLabel>(rValue);
            assert(pImageLabel && "Button has non-existent image set");
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            rButton.setIcon(QIcon(pImageLabel->pixmap()));
#else
            rButton.setIcon(QIcon(pImageLabel->pixmap(Qt::ReturnByValue)));
#endif
            // mark original label object for deletion
            deleteObject(pImageLabel);
        }
        else if (rKey == u"label")
        {
            rButton.setText(convertAccelerator(rValue));
        }
    }

    // The button's role (if any) will be read later and set by ::set_response()
    addButtonToButtonBox(rButton, pParentWidget, QMessageBox::ButtonRole::NoRole);
}

void QtBuilder::setCheckButtonProperties(QAbstractButton& rButton, stringmap& rProps,
                                         QWidget* pParentWidget)
{
    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"active")
            rButton.setChecked(toBool(rValue));
        else if (rKey == u"inconsistent" && toBool(rValue))
        {
            if (QCheckBox* pCheckBox = qobject_cast<QCheckBox*>(&rButton))
            {
                pCheckBox->setTristate(true);
                pCheckBox->setCheckState(Qt::PartiallyChecked);
            }
        }
    }

    setButtonProperties(rButton, rProps, pParentWidget);
}

void QtBuilder::setDialogProperties(QDialog& rDialog, stringmap& rProps)
{
    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"modal")
            rDialog.setModal(toBool(rValue));
        else if (rKey == u"title")
            rDialog.setWindowTitle(toQString(rValue));
    }
}

void QtBuilder::setEntryProperties(QLineEdit& rLineEdit, stringmap& rProps)
{
    auto aIt = rProps.find(u"placeholder-text"_ustr);
    if (aIt != rProps.end())
        rLineEdit.setPlaceholderText(toQString(aIt->second));

    aIt = rProps.find(u"text"_ustr);
    if (aIt != rProps.end())
        rLineEdit.setText(toQString(aIt->second));

    aIt = rProps.find(u"visibility"_ustr);
    if (aIt != rProps.end() && !toBool(aIt->second))
        rLineEdit.setEchoMode(QLineEdit::Password);
}

void QtBuilder::setItemViewProperties(const QAbstractItemView& rIconView, stringmap& rProps)
{
    auto aIt = rProps.find(u"activate-on-single-click"_ustr);
    if (aIt != rProps.end() && toBool(aIt->second))
        QtInstanceItemView::enableActivateOnSingleClick(rIconView);
}

static Qt::Alignment toQtAlign(std::u16string_view sValue, bool bHorizontal)
{
    Qt::Alignment eRet = bHorizontal ? Qt::AlignLeft : Qt::AlignTop;

    if (sValue == u"start")
        eRet = bHorizontal ? Qt::AlignLeft : Qt::AlignTop;
    else if (sValue == u"end")
        eRet = bHorizontal ? Qt::AlignRight : Qt::AlignBottom;
    else if (sValue == u"center")
        eRet = bHorizontal ? Qt::AlignHCenter : Qt::AlignVCenter;
    else if (sValue == u"baseline" && !bHorizontal)
        eRet = Qt::AlignBaseline;
    // "fill" is not currently used

    return eRet;
}

Qt::Alignment QtBuilder::getAlignment(stringmap& rProps)
{
    Qt::Alignment nAlign;

    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"halign")
            nAlign |= toQtAlign(rValue, true);
        else if (rKey == u"valign")
            nAlign |= toQtAlign(rValue, false);
    }

    return nAlign;
}

void QtBuilder::setWidgetAlignment(QWidget& rWidget, stringmap& rProps)
{
    Qt::Alignment nAlign = getAlignment(rProps);
    if (nAlign != 0)
    {
        // Cache for later if the widget needs to be re-added to the layout
        rWidget.setProperty(PROPERTY_ALIGNMENT, QVariant::fromValue(nAlign));

        if (QLayout* pLayout = rWidget.layout())
            pLayout->setAlignment(&rWidget, nAlign);
    }
}

void QtBuilder::setLayoutAlignment(QLayout& rLayout, stringmap& rProps)
{
    Qt::Alignment nAlign = getAlignment(rProps);
    if (nAlign != 0)
    {
        // Cache for later if the layout needs to be re-added to its parent layout
        rLayout.setProperty(PROPERTY_ALIGNMENT, QVariant::fromValue(nAlign));

        if (QLayout* pParentLayout = rLayout.layout())
            pParentLayout->setAlignment(&rLayout, nAlign);
    }
}

static Qt::Alignment toLabelAlign(const OUString& rValue, bool bHorizontal)
{
    float f = rValue.toFloat();

    // Match what Window::set_property() accepts
    assert(f == 0.0 || f == 1.0 || f == 0.5);
    if (f == 0.0)
        return bHorizontal ? Qt::AlignLeft : Qt::AlignTop;
    else if (f == 0.5)
        return bHorizontal ? Qt::AlignHCenter : Qt::AlignVCenter;
    else
        return bHorizontal ? Qt::AlignRight : Qt::AlignBottom;
}

void QtBuilder::setLabelProperties(QLabel& rLabel, stringmap& rProps, stringmap& rPango)
{
    Qt::Alignment nAlign;

    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"label")
            rLabel.setText(convertAccelerator(rValue));
        else if (rKey == u"wrap")
            rLabel.setWordWrap(toBool(rValue));
        else if (rKey == u"xalign")
            nAlign |= toLabelAlign(rValue, true);
        else if (rKey == u"yalign")
            nAlign |= toLabelAlign(rValue, false);
        else if (rKey == u"selectable" && toBool(rValue))
        {
            /* allow selection and keyboard navigation */
            rLabel.setTextInteractionFlags(rLabel.textInteractionFlags() | Qt::TextSelectableByMouse
                                           | Qt::TextSelectableByKeyboard);
            rLabel.setFocusPolicy(Qt::StrongFocus);
        }
    }

    if (nAlign != 0)
        rLabel.setAlignment(nAlign);

    QString sFontStyle;
    auto aIt = rPango.find("weight");
    if (aIt != rPango.end())
        sFontStyle += "font-weight: " + toQString(aIt->second) + ";";

    aIt = rPango.find("style");
    if (aIt != rPango.end())
        sFontStyle += "font-style: " + toQString(aIt->second) + ";";

    aIt = rPango.find("underline");
    if (aIt != rPango.end() && toBool(aIt->second))
        sFontStyle += "text-decoration: underline;";

    if (sFontStyle.size())
        rLabel.setStyleSheet("QLabel {" + sFontStyle + "}");
}

void QtBuilder::setMenuButtonProperties(QToolButton& rButton, stringmap& rProps,
                                        QWidget* pParentWidget)
{
    const OUString sMenu = extractPopupMenu(rProps);
    if (!sMenu.isEmpty())
    {
        QMenu* pMenu = get_menu(sMenu);
        assert(pMenu && "menu button references non-existing menu");
        rButton.setMenu(pMenu);
    }

    setToggleButtonProperties(rButton, rProps, pParentWidget);
}

void QtBuilder::setMessageDialogProperties(QMessageBox& rMessageBox, stringmap& rProps)
{
    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"buttons")
        {
            const VclButtonsType eButtons = BuilderBase::mapGtkToVclButtonsType(rValue);
            QtInstanceMessageDialog::addStandardButtons(rMessageBox, eButtons);
        }
        else if (rKey == u"text")
        {
            rMessageBox.setText(toQString(rValue));
        }
        else if (rKey == u"title")
        {
            rMessageBox.setWindowTitle(toQString(rValue));
        }
        else if (rKey == u"secondary-text")
        {
            rMessageBox.setInformativeText(toQString(rValue));
        }
        else if (rKey == u"message-type")
        {
            if (rValue == u"error")
                rMessageBox.setIcon(QMessageBox::Critical);
            else if (rValue == u"info")
                rMessageBox.setIcon(QMessageBox::Information);
            else if (rValue == u"question")
                rMessageBox.setIcon(QMessageBox::Question);
            else if (rValue == u"warning")
                rMessageBox.setIcon(QMessageBox::Warning);
            else
                assert(false && "Unhandled message-type");
        }
    }
}

void QtBuilder::setScaleProperties(QSlider& rSlider, stringmap& rProps)
{
    if (!hasOrientationVertical(rProps))
        rSlider.setOrientation(Qt::Horizontal);

    auto aAdjustmentIt = rProps.find("adjustment");
    if (aAdjustmentIt != rProps.end())
    {
        const Adjustment* pAdjustment = get_adjustment_by_name(aAdjustmentIt->second);
        assert(pAdjustment && "referenced adjustment doesn't exist");
        for (auto const & [ rKey, rValue ] : *pAdjustment)
        {
            if (rKey == u"upper")
                rSlider.setMaximum(rValue.toInt32());
            else if (rKey == u"lower")
                rSlider.setMinimum(rValue.toInt32());
            else if (rKey == "value")
                rSlider.setValue(rValue.toInt32());
            else if (rKey == "page-increment")
                rSlider.setPageStep(rValue.toInt32());
            else if (rKey == "step-increment")
                rSlider.setSingleStep(rValue.toInt32());
        }
    }
}

void QtBuilder::setSpinButtonProperties(QDoubleSpinBox& rSpinBox, stringmap& rProps)
{
    auto aDigitsIt = rProps.find(u"digits"_ustr);
    sal_Int32 nDigits = (aDigitsIt != rProps.end()) ? aDigitsIt->second.toInt32() : 0;
    rSpinBox.setDecimals(nDigits);

    auto aAdjustmentIt = rProps.find("adjustment");
    if (aAdjustmentIt != rProps.end())
    {
        const Adjustment* pAdjustment = get_adjustment_by_name(aAdjustmentIt->second);
        assert(pAdjustment && "referenced adjustment doesn't exist");
        for (auto const & [ rKey, rValue ] : *pAdjustment)
        {
            if (rKey == u"upper")
                rSpinBox.setMaximum(rValue.toDouble());
            else if (rKey == u"lower")
                rSpinBox.setMinimum(rValue.toDouble());
            else if (rKey == "value")
                rSpinBox.setValue(rValue.toDouble());
            else if (rKey == "step-increment")
                rSpinBox.setSingleStep(rValue.toDouble());
        }
    }
}

void QtBuilder::setTextViewProperties(QPlainTextEdit& rTextEdit, stringmap& rProps)
{
    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"accepts-tab")
        {
            rTextEdit.setTabChangesFocus(!toBool(rValue));
        }
        else if (rKey == u"buffer")
        {
            const TextBuffer* pTextBuffer = get_buffer_by_name(rValue);
            assert(pTextBuffer && "No TextBuffer with the given ID");
            auto aIt = pTextBuffer->find(u"text"_ustr);
            if (aIt != pTextBuffer->end())
                rTextEdit.setPlainText(toQString(aIt->second));
        }
        else if (rKey == u"editable")
        {
            rTextEdit.setReadOnly(!toBool(rValue));
        }
    }
}

void QtBuilder::setToggleButtonProperties(QToolButton& rButton, stringmap& rProps,
                                          QWidget* pParentWidget)
{
    setButtonProperties(rButton, rProps, pParentWidget);
    QtInstanceToggleButton::updateToolButtonStyle(rButton);
}

void QtBuilder::setWidgetProperties(QWidget& rWidget, stringmap& rProps)
{
    auto aHeightRequest = rProps.find(u"height-request"_ustr);
    if (aHeightRequest != rProps.end())
        rWidget.setMinimumHeight(aHeightRequest->second.toInt32());
    auto aSensitiveIt = rProps.find(u"sensitive"_ustr);
    if (aSensitiveIt != rProps.end())
        rWidget.setEnabled(toBool(aSensitiveIt->second));
    auto aWidthRequestIt = rProps.find(u"width-request"_ustr);
    if (aWidthRequestIt != rProps.end())
        rWidget.setMinimumWidth(aWidthRequestIt->second.toInt32());

    // For QWidget and children, 0 means "unset" and allows Qt to
    // use the system theme for that dimension. (in contrast to
    // QLayout which uses -1...)
    sal_Int32 nLeft = 0, nTop = 0, nRight = 0, nBottom = 0;
    getMargins(rProps, nLeft, nTop, nRight, nBottom);
    rWidget.setContentsMargins(nLeft, nTop, nRight, nBottom);
}

QWidget* QtBuilder::windowForObject(QObject* pObject)
{
    if (QWidget* pWidget = qobject_cast<QWidget*>(pObject))
        return pWidget->window();

    if (QLayout* pLayout = qobject_cast<QLayout*>(pObject))
    {
        if (QWidget* pParentWidget = pLayout->parentWidget())
            return pParentWidget->window();
    }

    return nullptr;
}

void QtBuilder::setGridLayoutProperties(QGridLayout& rGridLayout, stringmap& rProps)
{
    auto aIt = rProps.find(u"row-spacing"_ustr);
    if (aIt != rProps.end())
        rGridLayout.setVerticalSpacing(aIt->second.toUInt32());

    aIt = rProps.find(u"column-spacing"_ustr);
    if (aIt != rProps.end())
        rGridLayout.setHorizontalSpacing(aIt->second.toUInt32());
}

void QtBuilder::getMargins(stringmap& rProps, sal_Int32& nLeft, sal_Int32& nTop, sal_Int32& nRight,
                           sal_Int32& nBottom)
{
    for (auto const & [ rKey, rValue ] : rProps)
    {
        if (rKey == u"margin-start")
            nLeft = rValue.toUInt32();
        else if (rKey == u"margin-top")
            nTop = rValue.toUInt32();
        else if (rKey == u"margin-end")
            nRight = rValue.toUInt32();
        else if (rKey == u"margin-bottom")
            nBottom = rValue.toUInt32();
    }
}

void QtBuilder::setLayoutMargins(QLayout& rLayout, stringmap& rProps)
{
    // For QLayout and children, -1 means "unset" and allows Qt to
    // use the system theme for that dimension. (in contrast to
    // QWidget which uses 0...)
    sal_Int32 nLeft = -1, nTop = -1, nRight = -1, nBottom = -1;

    getMargins(rProps, nLeft, nTop, nRight, nBottom);
    rLayout.setContentsMargins(nLeft, nTop, nRight, nBottom);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */

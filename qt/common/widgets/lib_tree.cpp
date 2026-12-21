/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014 Henner Zeller <h.zeller@acm.org>
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, you may find one here:
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.html
 * or you may search the http://www.gnu.org website for the version 2 license,
 * or you may write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA
 */

/**
 * @file lib_tree.cpp
 * LIB_TREE of the Qt build (common/widgets/lib_tree.cpp with wxWidgets): a QLineEdit to search,
 * a menu to sort, the QTreeView of the LIB_TREE_MODEL_ADAPTER and an HTML_WINDOW for the details.
 * The items hovered by the mouse show their preview (the adapter draws it) in a popup next to the
 * tree, as with wxWidgets.
 */

#include <widgets/lib_tree.h>

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDesktopServices>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <bitmaps.h>
#include <common.h>
#include <core/kicad_algo.h>
#include <pgm_base.h>
#include <settings/settings_manager.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/tool_interactive.h>
#include <tool/tool_manager.h>
#include <widgets/bitmap_button.h>
#include <wx/popupwin.h>

#include <qt_strings.h>
#include <ui_hooks.h>

#include <algorithm>


constexpr int RECENT_SEARCHES_MAX = 10;

/// The size of the preview of the hovered items, and the time the mouse stays on an item before
/// its preview is shown (as with wxWidgets)
static const QSize PREVIEW_SIZE( 240, 200 );
constexpr int      HOVER_TIMER_MILLIS = 400;

static std::map<wxString, std::vector<wxString>> g_recentSearches;


namespace
{

/// The hotkey of KiCad of a key event of Qt (the key code and the modifiers MD_...).
int hotkeyOf( const QKeyEvent* aEvent )
{
    int hotkey = aEvent->key();

    // The letters are the upper case ASCII codes in KiCad, as in Qt
    if( aEvent->modifiers() & Qt::ControlModifier )
        hotkey |= MD_CTRL;

    if( aEvent->modifiers() & Qt::AltModifier )
        hotkey |= MD_ALT;

    if( aEvent->modifiers() & Qt::ShiftModifier )
        hotkey |= MD_SHIFT;

    if( aEvent->modifiers() & Qt::MetaModifier )
        hotkey |= MD_META;

    return hotkey;
}

} // namespace


LIB_TREE::LIB_TREE( QWidget* aParent, const wxString& aRecentSearchesKey,
                    wxObjectDataPtr<LIB_TREE_MODEL_ADAPTER>& aAdapter, int aFlags,
                    HTML_WINDOW* aDetails ) :
        QWidget( aParent ),
        m_adapter( aAdapter ),
        m_query_ctrl( nullptr ),
        m_sort_ctrl( nullptr ),
        m_details_ctrl( nullptr ),
        m_debounceTimer( nullptr ),
        m_inTimerEvent( false ),
        m_recentSearchesKey( aRecentSearchesKey ),
        m_filtersSizer( nullptr ),
        m_previewDisabled( false ),
        m_hoverTimer( nullptr )
{
    QVBoxLayout* sizer = new QVBoxLayout( this );
    sizer->setContentsMargins( 0, 0, 0, 0 );
    sizer->setSpacing( 0 );

    // Search text control
    if( aFlags & SEARCH )
    {
        QHBoxLayout* search_sizer = new QHBoxLayout();
        search_sizer->setContentsMargins( 0, 0, 0, 0 );
        search_sizer->setSpacing( 4 );

        m_query_ctrl = new QLineEdit( this );
        m_query_ctrl->setClearButtonEnabled( true );
        search_sizer->addWidget( m_query_ctrl, 1 );

        QFrame* separator = new QFrame( this );
        separator->setFrameShape( QFrame::VLine );
        separator->setFrameShadow( QFrame::Sunken );
        search_sizer->addWidget( separator );

        m_sort_ctrl = new BITMAP_BUTTON( this );
        m_sort_ctrl->SetBitmap( KiBitmapBundle( BITMAPS::config ) );
        search_sizer->addWidget( m_sort_ctrl );

        QObject::connect( m_sort_ctrl, &QAbstractButton::pressed, this,
                [this]()
                {
                    QMenu menu( this );

                    QAction* bestMatch = menu.addAction( ToQString( _( "Sort by Best Match" ) ) );
                    QAction* alphabetic = menu.addAction( ToQString( _( "Sort Alphabetically" ) ) );
                    menu.addSeparator();
                    QAction* expandAll = menu.addAction( ToQString( ACTIONS::expandAll.GetMenuItem() ) );
                    QAction* collapseAll = menu.addAction( ToQString( ACTIONS::collapseAll.GetMenuItem() ) );

                    bestMatch->setCheckable( true );
                    alphabetic->setCheckable( true );

                    if( m_adapter->GetSortMode() == LIB_TREE_MODEL_ADAPTER::BEST_MATCH )
                        bestMatch->setChecked( true );
                    else
                        alphabetic->setChecked( true );

                    QAction* chosen = menu.exec( m_sort_ctrl->mapToGlobal(
                            QPoint( 0, m_sort_ctrl->height() ) ) );

                    if( chosen == bestMatch )
                    {
                        m_adapter->SetSortMode( LIB_TREE_MODEL_ADAPTER::BEST_MATCH );
                        Regenerate( true );
                    }
                    else if( chosen == alphabetic )
                    {
                        m_adapter->SetSortMode( LIB_TREE_MODEL_ADAPTER::ALPHABETIC );
                        Regenerate( true );
                    }
                    else if( chosen == expandAll )
                    {
                        ExpandAll();
                    }
                    else if( chosen == collapseAll )
                    {
                        CollapseAll();
                    }
                } );

        sizer->addLayout( search_sizer );

        m_debounceTimer = new QTimer( this );
        m_debounceTimer->setSingleShot( true );

        QObject::connect( m_debounceTimer, &QTimer::timeout, this, [this]() { onDebounceTimer(); } );
        QObject::connect( m_query_ctrl, &QLineEdit::textChanged, this, [this]() { onQueryText(); } );

        KIQT::FilterEvents( m_query_ctrl,
                [this]( QEvent* aEvent )
                {
                    if( aEvent->type() == QEvent::KeyPress )
                        return onQueryKey( static_cast<QKeyEvent*>( aEvent ) );

                    return false;
                } );
    }

    if( aFlags & FILTERS )
    {
        m_filtersSizer = new wxBoxSizer( wxVERTICAL );
        m_filtersSizer->setContentsMargins( 4, 0, 0, 0 );
        sizer->addLayout( m_filtersSizer );
    }

    // Tree control
    m_tree_ctrl = new LIB_TREE_VIEW( this );
    m_tree_ctrl->setSelectionMode( ( aFlags & MULTISELECT ) ? QAbstractItemView::ExtendedSelection
                                                            : QAbstractItemView::SingleSelection );
    m_tree_ctrl->setSelectionBehavior( QAbstractItemView::SelectRows );
    m_tree_ctrl->setUniformRowHeights( true );
    m_tree_ctrl->setContextMenuPolicy( Qt::CustomContextMenu );
    m_tree_ctrl->header()->setContextMenuPolicy( Qt::CustomContextMenu );
    m_tree_ctrl->header()->setStretchLastSection( true );
    m_tree_ctrl->setExpandsOnDoubleClick( false );

    m_adapter->AttachTo( m_tree_ctrl );

    sizer->addWidget( m_tree_ctrl, 5 );

    // Description panel
    if( aFlags & DETAILS )
    {
        if( !aDetails )
        {
            m_details_ctrl = new HTML_WINDOW( this );
            m_details_ctrl->setMinimumHeight( 80 );
            sizer->addSpacing( 5 );
            sizer->addWidget( m_details_ctrl, 2 );
        }
        else
        {
            m_details_ctrl = aDetails;
        }

        m_details_ctrl->setOpenLinks( false );

        QObject::connect( m_details_ctrl, &QTextBrowser::anchorClicked, this,
                          [this]( const QUrl& aUrl ) { onDetailsLink( ToWxString( aUrl.toString() ) ); } );
    }

    QObject::connect( m_tree_ctrl, &QAbstractItemView::activated, this, [this]() { onTreeActivate(); } );
    QObject::connect( m_tree_ctrl, &QAbstractItemView::doubleClicked, this, [this]() { onTreeActivate(); } );

    QObject::connect( m_tree_ctrl->selectionModel(), &QItemSelectionModel::selectionChanged, this,
                      [this]() { onTreeSelect(); } );

    QObject::connect( m_tree_ctrl, &QWidget::customContextMenuRequested, this,
                      [this]( const QPoint& aPos ) { onItemContextMenu( aPos ); } );

    QObject::connect( m_tree_ctrl->header(), &QWidget::customContextMenuRequested, this,
                      [this]( const QPoint& aPos ) { onHeaderContextMenu( aPos ); } );

    // The preview of the hovered items: the moves of the mouse over the items of the tree
    m_hoverTimer = new QTimer( this );
    m_hoverTimer->setSingleShot( true );
    QObject::connect( m_hoverTimer, &QTimer::timeout, this, [this]() { onHoverTimer(); } );

    // The columns offered once their data lands are fitted once the tree is on screen (the idle
    // events of the wxWidgets build); a fit with nothing pending returns at once
    QTimer* fitTimer = new QTimer( this );
    fitTimer->setInterval( 300 );
    QObject::connect( fitTimer, &QTimer::timeout, this, [this]() { m_adapter->FitOfferedColumn(); } );
    fitTimer->start();

    m_tree_ctrl->setMouseTracking( true );
    m_tree_ctrl->viewport()->setMouseTracking( true );

    KIQT::FilterEvents( m_tree_ctrl->viewport(),
            [this]( QEvent* aEvent )
            {
                switch( aEvent->type() )
                {
                case QEvent::MouseMove:
                    onTreeMouseMove( static_cast<QMouseEvent*>( aEvent )->position().toPoint() );
                    break;

                case QEvent::MouseButtonPress:
                case QEvent::MouseButtonDblClick:
                case QEvent::Wheel:
                case QEvent::Leave:
                case QEvent::Hide:
                    m_hoverTimer->stop();
                    hidePreview();
                    break;

                default:
                    break;
                }

                return false;
            } );

    // The view scrolled, or the window of the tree is no longer the active one (another
    // window, a menu or a dialog): no preview
    for( QScrollBar* scrollBar : { m_tree_ctrl->verticalScrollBar(),
                                   m_tree_ctrl->horizontalScrollBar() } )
    {
        QObject::connect( scrollBar, &QScrollBar::valueChanged, this,
                          [this]()
                          {
                              m_hoverTimer->stop();
                              hidePreview();
                          } );
    }

    QObject::connect( qApp, &QApplication::focusChanged, this,
                      [this]()
                      {
                          if( m_previewWindow && !canShowPreview() )
                          {
                              m_hoverTimer->stop();
                              hidePreview();
                          }
                      } );

    // Process hotkeys when the tree control has focus:
    KIQT::FilterEvents( m_tree_ctrl,
            [this]( QEvent* aEvent )
            {
                if( aEvent->type() == QEvent::KeyPress )
                    return onTreeKey( static_cast<QKeyEvent*>( aEvent ) );

                return false;
            } );

    if( m_query_ctrl )
    {
        m_query_ctrl->setPlaceholderText( ToQString( _( "Search" ) ) );
        m_query_ctrl->setFocus();
        updateRecentSearchMenu();

        // Force an update of the adapter with the empty text to ensure preselect is done
        Regenerate( false );
    }
    else
    {
        // There may be a part preselected in the model. Make sure it is displayed.
        // Regenerate does this in the other branch
        postPreselectEvent();
    }
}


LIB_TREE::~LIB_TREE()
{
    // Stop the timer during destruction early to avoid potential race conditions
    if( m_debounceTimer )
        m_debounceTimer->stop();

    // The preview (a window of the top level window of the tree) goes with the tree
    ShutdownPreviews();

    // The model lives as long as its references: the view must not use it any more
    m_tree_ctrl->setModel( nullptr );
}


void LIB_TREE::ShutdownPreviews()
{
    if( m_hoverTimer )
        m_hoverTimer->stop();

    m_previewDisabled = true;
    m_previewItem = QPersistentModelIndex();

    if( m_previewWindow )
    {
        // Shutdown the preview window's canvas
        m_adapter->ShutdownPreview( m_previewWindow );

        m_previewWindow->hide();
        delete m_previewWindow.data();
    }
}


bool LIB_TREE::canShowPreview() const
{
    if( m_previewDisabled || !m_tree_ctrl->isVisible() )
        return false;

    // The window of the tree is the active one (not while a menu, a dialog or another window
    // is used)
    // The frame of the tree is the active window (or the preview, if the system activated it)
    QWidget* active = QApplication::activeWindow();

    if( active && m_previewWindow && active == m_previewWindow.data() )
        active = window();

    return active && active == window() && !QApplication::activePopupWidget()
           && !QApplication::activeModalWidget();
}


void LIB_TREE::onTreeMouseMove( const QPoint& aPos )
{
    if( !canShowPreview() )
    {
        m_hoverTimer->stop();
        hidePreview();
        return;
    }

    QModelIndex item = m_tree_ctrl->indexAt( aPos );

    if( item.isValid() )
        item = item.siblingAtColumn( 0 );

    // A preview is shown: it follows the mouse from an item to the next one
    if( m_previewItem.isValid() )
    {
        if( item != QModelIndex( m_previewItem ) )
            showPreview( item );

        return;
    }

    // Else the mouse has to stay on an item for a while
    if( m_hoverPos != aPos )
    {
        m_hoverPos = aPos;
        m_hoverItem = item;
        m_hoverItemRect = item.isValid() ? m_tree_ctrl->visualRect( item ) : QRect();
        m_hoverTimer->start( HOVER_TIMER_MILLIS );
    }
}


void LIB_TREE::onHoverTimer()
{
    hidePreview();

    // The mouse is still over the tree (it would have stopped the timer when leaving it)
    if( !canShowPreview() )
        return;

    QModelIndex item = m_tree_ctrl->indexAt( m_hoverPos );

    if( item.isValid() )
        item = item.siblingAtColumn( 0 );

    // The same item at the same place (the view was not scrolled), and not the selected item
    // (it is shown by the editor)
    if( item.isValid() && item == QModelIndex( m_hoverItem )
            && m_tree_ctrl->visualRect( item ) == m_hoverItemRect
            && !m_tree_ctrl->selectionModel()->isRowSelected( item.row(), item.parent() ) )
    {
        showPreview( item );
    }
}


void LIB_TREE::showPreview( const QModelIndex& aIndex )
{
    wxDataViewItem item = LIB_TREE_MODEL_ADAPTER::ToItem( LIB_TREE_MODEL_ADAPTER::ToNode( aIndex ) );

    if( !aIndex.isValid() || !item.IsOk() || !m_adapter->HasPreview( item ) )
    {
        hidePreview();
        return;
    }

    m_previewItem = QPersistentModelIndex( aIndex );

    if( !m_previewWindow )
    {
        m_previewWindow = new wxPopupWindow( window() );

        // The mouse goes through the preview (to the tree under it), and the preview does not
        // take the activation of the frame (Windows activates a window shown, the preview would
        // then be hidden as the frame is no longer the active one)
        m_previewWindow->setWindowFlag( Qt::WindowTransparentForInput, true );
        m_previewWindow->setWindowFlag( Qt::WindowDoesNotAcceptFocus, true );
        m_previewWindow->setAttribute( Qt::WA_ShowWithoutActivating, true );
    }

    m_previewWindow->resize( PREVIEW_SIZE );

    m_adapter->ShowPreview( m_previewWindow, item );

    // Next to the tree, at the height of the mouse: on its right side, or on its left side when
    // the screen has no room there (a tree docked on the right side of the frame)
    QPoint  treeTopLeft = m_tree_ctrl->mapToGlobal( QPoint( 0, 0 ) );
    QPoint  pos( treeTopLeft.x() + m_tree_ctrl->width() + 2,
                 QCursor::pos().y() - PREVIEW_SIZE.height() / 2 );
    QScreen* scr = m_tree_ctrl->screen() ? m_tree_ctrl->screen() : QGuiApplication::primaryScreen();

    if( scr )
    {
        QRect area = scr->availableGeometry();

        if( pos.x() + PREVIEW_SIZE.width() > area.right() )
            pos.setX( treeTopLeft.x() - PREVIEW_SIZE.width() - 2 );

        pos.setX( std::clamp( pos.x(), area.left(),
                              std::max( area.left(), area.right() - PREVIEW_SIZE.width() ) ) );
        pos.setY( std::clamp( pos.y(), area.top(),
                              std::max( area.top(), area.bottom() - PREVIEW_SIZE.height() ) ) );
    }

    m_previewWindow->move( pos );
    m_previewWindow->show();
    m_previewWindow->raise();
}


void LIB_TREE::hidePreview()
{
    m_previewItem = QPersistentModelIndex();

    if( m_previewWindow )
        m_previewWindow->hide();
}


void LIB_TREE::ShowChangedLanguage()
{
    if( m_query_ctrl )
        m_query_ctrl->setPlaceholderText( ToQString( _( "Search" ) ) );

    if( m_adapter )
        m_adapter->ShowChangedLanguage();
}


QModelIndex LIB_TREE::currentSelection() const
{
    QItemSelectionModel* selection = m_tree_ctrl->selectionModel();

    if( !selection )
        return QModelIndex();

    QModelIndexList rows = selection->selectedRows();

    if( rows.size() != 1 )
        return rows.isEmpty() ? QModelIndex() : selection->currentIndex();

    return rows.first();
}


int LIB_TREE::GetSelectionCount() const
{
    QItemSelectionModel* selection = m_tree_ctrl->selectionModel();
    return selection ? static_cast<int>( selection->selectedRows().size() ) : 0;
}


LIB_ID LIB_TREE::GetSelectedLibId( int* aUnit ) const
{
    QModelIndex sel = currentSelection();

    if( !sel.isValid() )
        return LIB_ID();

    LIB_TREE_NODE* node = m_adapter->GetTreeNodeFor( sel );

    if( !node || node->m_IsAlreadyPlacedGroup || node->m_IsRecentlyUsedGroup )
        return LIB_ID();

    if( aUnit )
        *aUnit = m_adapter->GetUnitFor( sel );

    return m_adapter->GetAliasFor( sel );
}


int LIB_TREE::GetSelectedLibIds( std::vector<LIB_ID>& aSelection, std::vector<int>* aUnit ) const
{
    QModelIndexList selection = m_tree_ctrl->selectionModel()->selectedRows();

    for( const QModelIndex& item : selection )
    {
        aSelection.emplace_back( m_adapter->GetAliasFor( item ) );

        if( aUnit )
            aUnit->emplace_back( m_adapter->GetUnitFor( item ) );
    }

    return static_cast<int>( selection.size() );
}


LIB_TREE_NODE* LIB_TREE::GetCurrentTreeNode() const
{
    QModelIndex sel = currentSelection();

    if( !sel.isValid() )
        return nullptr;

    return m_adapter->GetTreeNodeFor( sel );
}


int LIB_TREE::GetSelectedTreeNodes( std::vector<LIB_TREE_NODE*>& aSelection ) const
{
    QModelIndexList selection = m_tree_ctrl->selectionModel()->selectedRows();

    for( const QModelIndex& item : selection )
        aSelection.push_back( m_adapter->GetTreeNodeFor( item ) );

    return static_cast<int>( selection.size() );
}


void LIB_TREE::SelectLibId( const LIB_ID& aLibId )
{
    QModelIndex item = m_adapter->ToIndex( m_adapter->FindItem( aLibId ) );

    // Expand the parent library so the row is visible and can be selected/scrolled to.
    for( QModelIndex parent = item.parent(); parent.isValid(); parent = parent.parent() )
        m_tree_ctrl->expand( parent );

    selectIfValid( item );
}


void LIB_TREE::CenterLibId( const LIB_ID& aLibId )
{
    centerIfValid( m_adapter->ToIndex( m_adapter->FindItem( aLibId ) ) );
}


void LIB_TREE::Unselect()
{
    m_tree_ctrl->clearSelection();
}


void LIB_TREE::ExpandLibId( const LIB_ID& aLibId )
{
    expandIfValid( m_adapter->ToIndex( m_adapter->FindItem( aLibId ) ) );
}


std::vector<LIB_ID> LIB_TREE::GetExpandedLibraries() const
{
    std::vector<LIB_ID> expanded;

    for( int row = 0; row < m_adapter->rowCount(); ++row )
    {
        QModelIndex item = m_adapter->index( row, 0 );

        if( m_tree_ctrl->isExpanded( item ) )
        {
            if( LIB_TREE_NODE* node = m_adapter->GetTreeNodeFor( item ) )
                expanded.push_back( node->m_LibId );
        }
    }

    return expanded;
}


void LIB_TREE::ExpandAll()
{
    m_tree_ctrl->expandAll();
}


void LIB_TREE::CollapseAll()
{
    m_tree_ctrl->collapseAll();
}


void LIB_TREE::SetSearchString( const wxString& aSearchString )
{
    if( !m_query_ctrl )
        return;

    // Without the event of a change of the text (wxTextEntry::ChangeValue())
    QSignalBlocker blocker( m_query_ctrl );
    m_query_ctrl->setText( ToQString( aSearchString ) );
}


wxString LIB_TREE::GetSearchString() const
{
    return m_query_ctrl ? ToWxString( m_query_ctrl->text() ) : wxString();
}


void LIB_TREE::updateRecentSearchMenu()
{
    if( !m_query_ctrl )
        return;

    wxString newEntry = GetSearchString();

    std::vector<wxString>& recents = g_recentSearches[ m_recentSearchesKey ];

    if( !newEntry.IsEmpty() )
    {
        if( alg::contains( recents, newEntry ) )
            std::erase( recents, newEntry );

        if( recents.size() >= RECENT_SEARCHES_MAX )
            recents.pop_back();

        recents.insert( recents.begin(), newEntry );
    }

    // The recent searches are in the menu of the search icon of the field
    for( QAction* action : m_query_ctrl->actions() )
    {
        m_query_ctrl->removeAction( action );
        action->deleteLater();
    }

    QAction* recentAction = m_query_ctrl->addAction( KiBitmapBundle( BITMAPS::find ), QLineEdit::LeadingPosition );
    recentAction->setToolTip( ToQString( recents.empty() ? _( "recent searches" ) : wxString() ) );

    QObject::connect( recentAction, &QAction::triggered, this,
            [this]()
            {
                QMenu                        menu( this );
                const std::vector<wxString>& searches = g_recentSearches[ m_recentSearchesKey ];

                for( const wxString& recent : searches )
                {
                    QAction* item = menu.addAction( ToQString( recent ) );
                    QObject::connect( item, &QAction::triggered, this,
                                      [this, recent]() { m_query_ctrl->setText( ToQString( recent ) ); } );
                }

                if( searches.empty() )
                    menu.addAction( ToQString( _( "recent searches" ) ) )->setEnabled( false );

                menu.exec( m_query_ctrl->mapToGlobal( QPoint( 0, m_query_ctrl->height() ) ) );
            } );
}


void LIB_TREE::Regenerate( bool aKeepState )
{
    STATE current;

    // Store the state
    if( aKeepState )
        current = getState();

    m_adapter->UpdateSearchString( GetSearchString(), aKeepState );
    postPreselectEvent();

    // Restore the state
    if( aKeepState )
        setState( current );

    expandResultsGroups();

    wxString filter = GetSearchString();

    if( m_queryChanged && filter != m_reportedQuery )
    {
        m_reportedQuery = filter;
        m_queryChanged( filter );
    }
}


void LIB_TREE::RefillGroup( LIB_TREE_NODE_LIBRARY& aGroup, const std::function<void( LIB_TREE_NODE_LIBRARY& )>& aFill )
{
    STATE          current = getState();
    LIB_TREE_NODE* selected = GetCurrentTreeNode();
    LIB_TREE_NODE* selectedGroup = selected;

    while( selectedGroup && selectedGroup->m_Type != LIB_TREE_NODE::TYPE::LIBRARY )
        selectedGroup = selectedGroup->m_Parent;

    {
        // The selection only blinks, so a pending choice must not see it
        QSignalBlocker blocker( m_tree_ctrl->selectionModel() );

        m_adapter->RefillGroup( aGroup, aFill );
        setState( current );

        // getState cannot name a row in another outside-search group, though the row survives the refill
        if( selectedGroup && selectedGroup != &aGroup && selectedGroup->m_IsExternalResultsGroup )
        {
            QModelIndex index = m_adapter->ToIndex( selected );

            if( index.isValid() )
            {
                m_tree_ctrl->setCurrentIndex( index );
                m_tree_ctrl->selectionModel()->select( index, QItemSelectionModel::ClearAndSelect
                                                                      | QItemSelectionModel::Rows );
            }
        }
    }

    // The selection may have changed while the blocker hid it
    m_tree_ctrl->viewport()->update();

    // The selected row itself was replaced
    if( selectedGroup == &aGroup )
        postPreselectEvent();

    expandResultsGroups();
}


void LIB_TREE::expandResultsGroups()
{
    for( int row = 0; row < m_adapter->rowCount(); ++row )
    {
        QModelIndex    item = m_adapter->index( row, 0 );
        LIB_TREE_NODE* group = m_adapter->GetTreeNodeFor( item );

        if( group && group->m_IsExternalResultsGroup && !group->m_Children.empty() )
            m_tree_ctrl->expand( item );
    }
}


void LIB_TREE::RefreshLibTree()
{
    m_adapter->RefreshTree();
}


void LIB_TREE::RefreshFiltered()
{
    if( !m_query_ctrl || m_query_ctrl->text().isEmpty() )
    {
        RefreshLibTree();
        return;
    }

    std::vector<LIB_ID> selection;
    GetSelectedLibIds( selection );

    Regenerate( true );

    // Regenerate keeps one row at most and selects the best match when nothing was selected
    QItemSelection items;

    for( const LIB_ID& libId : selection )
    {
        QModelIndex index = m_adapter->ToIndex( m_adapter->FindItem( libId ) );

        if( index.isValid() )
            items.select( index, index );
    }

    if( !items.isEmpty() )
    {
        m_tree_ctrl->selectionModel()->select( items, QItemSelectionModel::ClearAndSelect
                                                              | QItemSelectionModel::Rows );
    }
}


wxWindow* LIB_TREE::GetFocusTarget()
{
    if( m_query_ctrl )
        return wxWindowFromQt( m_query_ctrl );
    else
        return wxWindowFromQt( m_tree_ctrl );
}


void LIB_TREE::FocusSearchFieldIfExists()
{
    if( m_query_ctrl )
        m_query_ctrl->setFocus();
}


void LIB_TREE::toggleExpand( const QModelIndex& aTreeId )
{
    if( !aTreeId.isValid() )
        return;

    m_tree_ctrl->setExpanded( aTreeId, !m_tree_ctrl->isExpanded( aTreeId ) );
}


void LIB_TREE::selectIfValid( const QModelIndex& aTreeId )
{
    if( aTreeId.isValid() )
    {
        m_tree_ctrl->scrollTo( aTreeId );
        m_tree_ctrl->setCurrentIndex( aTreeId );
        m_tree_ctrl->selectionModel()->select( aTreeId, QItemSelectionModel::ClearAndSelect
                                                                | QItemSelectionModel::Rows );
        postPreselectEvent();
    }
}


void LIB_TREE::centerIfValid( const QModelIndex& aTreeId )
{
    if( aTreeId.isValid() )
        m_tree_ctrl->scrollTo( aTreeId, QAbstractItemView::PositionAtCenter );
}


void LIB_TREE::expandIfValid( const QModelIndex& aTreeId )
{
    if( aTreeId.isValid() && !m_tree_ctrl->isExpanded( aTreeId ) )
        m_tree_ctrl->expand( aTreeId );
}


void LIB_TREE::postPreselectEvent()
{
    // From the event loop, as the event of the wxWidgets build
    QMetaObject::invokeMethod( this, [this]() { onPreselect(); }, Qt::QueuedConnection );
}


void LIB_TREE::postSelectEvent()
{
    QMetaObject::invokeMethod( this,
            [this]()
            {
                if( m_chosenHandler )
                    m_chosenHandler();

                sendEventToParents( EVT_LIBITEM_CHOSEN );
            },
            Qt::QueuedConnection );
}


LIB_TREE::STATE LIB_TREE::getState() const
{
    STATE state;

    for( int row = 0; row < m_adapter->rowCount(); ++row )
    {
        QModelIndex item = m_adapter->index( row, 0 );

        if( m_tree_ctrl->isExpanded( item ) )
            state.expanded.push_back( m_adapter->GetTreeNodeFor( item ) );
    }

    LIB_TREE_NODE* group = GetCurrentTreeNode();

    while( group && group->m_Type != LIB_TREE_NODE::TYPE::LIBRARY )
        group = group->m_Parent;

    // A row of an outside search shares its LIB_ID with the library copy, which is all setState can find
    if( !group || !group->m_IsExternalResultsGroup )
        state.selection = GetSelectedLibId();

    return state;
}


void LIB_TREE::setState( const STATE& aState )
{
    for( const LIB_TREE_NODE* node : aState.expanded )
    {
        QModelIndex item = m_adapter->ToIndex( node );

        if( item.isValid() )
            m_tree_ctrl->expand( item );
    }

    if( !aState.selection.GetLibItemName().empty() || !aState.selection.GetLibNickname().empty() )
        SelectLibId( aState.selection );
}


void LIB_TREE::onQueryText()
{
    m_debounceTimer->start( 200 );
}


void LIB_TREE::onDebounceTimer()
{
    m_inTimerEvent = true;
    Regenerate( false );
    m_inTimerEvent = false;
}


bool LIB_TREE::onQueryKey( QKeyEvent* aEvent )
{
    int hotkey = hotkeyOf( aEvent );

    if( hotkey == ACTIONS::expandAll.GetHotKey() || hotkey == ACTIONS::expandAll.GetHotKeyAlt() )
    {
        m_tree_ctrl->expandAll();
        return true;
    }
    else if( hotkey == ACTIONS::collapseAll.GetHotKey() || hotkey == ACTIONS::collapseAll.GetHotKeyAlt() )
    {
        m_tree_ctrl->collapseAll();
        return true;
    }

    QModelIndex sel = currentSelection();

    if( !sel.isValid() )
        sel = m_adapter->ToIndex( m_adapter->GetCurrentDataViewItem() );

    LIB_TREE_NODE::TYPE type = sel.isValid() ? m_adapter->GetTypeFor( sel )
                                             : LIB_TREE_NODE::TYPE::INVALID;

    switch( aEvent->key() )
    {
    case Qt::Key_Up:
        updateRecentSearchMenu();
        selectIfValid( sel.isValid() ? m_tree_ctrl->indexAbove( sel ) : sel );
        return true;

    case Qt::Key_Down:
        updateRecentSearchMenu();
        selectIfValid( sel.isValid() ? m_tree_ctrl->indexBelow( sel ) : m_adapter->index( 0, 0 ) );
        return true;

    case Qt::Key_Plus:
        if( !( aEvent->modifiers() & Qt::KeypadModifier ) )
            return false;

        updateRecentSearchMenu();

        if( type == LIB_TREE_NODE::TYPE::LIBRARY )
            m_tree_ctrl->expand( sel );

        return true;

    case Qt::Key_Minus:
        if( !( aEvent->modifiers() & Qt::KeypadModifier ) )
            return false;

        updateRecentSearchMenu();

        if( type == LIB_TREE_NODE::TYPE::LIBRARY )
            m_tree_ctrl->collapse( sel );

        return true;

    case Qt::Key_Return:
    case Qt::Key_Enter:
        updateRecentSearchMenu();

        if( GetSelectedLibId().IsValid() )
            postSelectEvent();
        else if( type == LIB_TREE_NODE::TYPE::LIBRARY )
            toggleExpand( sel );

        return true;

    default:
        return false;   // Any other key: pass on to search box directly.
    }
}


bool LIB_TREE::onTreeKey( QKeyEvent* aEvent )
{
    // Bare Left/Right collapse/expand the focused node. Consume them here so they
    // do not fall through to the global cursorLeft/cursorRight canvas actions.
    if( aEvent->modifiers() == Qt::NoModifier
        && ( aEvent->key() == Qt::Key_Left || aEvent->key() == Qt::Key_Right ) )
    {
        QModelIndex sel = currentSelection();

        if( !sel.isValid() )
            sel = m_adapter->ToIndex( m_adapter->GetCurrentDataViewItem() );

        if( sel.isValid() )
            m_tree_ctrl->setExpanded( sel, aEvent->key() == Qt::Key_Right );

        return true;
    }

    // The arrows move in the tree itself
    if( aEvent->key() == Qt::Key_Up || aEvent->key() == Qt::Key_Down )
        return false;

    if( onQueryKey( aEvent ) )
        return true;

    if( TOOL_INTERACTIVE* tool = m_adapter->GetContextMenuTool() )
    {
        // Canvas delete hotkeys act on the item under the cursor, not on the tree selection
        if( ( aEvent->key() == Qt::Key_Delete || aEvent->key() == Qt::Key_Backspace )
            && !( aEvent->modifiers() & ~( Qt::ShiftModifier | Qt::KeypadModifier ) ) )
        {
            return true;
        }

        if( tool->GetManager()->GetActionManager()->RunHotKey( hotkeyOf( aEvent ) ) )
            return true;
    }

    return false;
}


void LIB_TREE::onTreeSelect()
{
    if( !m_inTimerEvent )
        updateRecentSearchMenu();

    postPreselectEvent();
}


void LIB_TREE::onTreeActivate()
{
    if( !m_inTimerEvent )
        updateRecentSearchMenu();

    if( !GetSelectedLibId().IsValid() )
        toggleExpand( currentSelection() );     // Expand library/part units subtree
    else
        postSelectEvent();                      // Open symbol/footprint
}


void LIB_TREE::onDetailsLink( const wxString& aHref )
{
    PROJECT& prj = Pgm().GetSettingsManager().Prj();
    wxString docname = ExpandEnvVarSubstitutions( aHref, &prj );

    QDesktopServices::openUrl( QUrl::fromUserInput( ToQString( docname ) ) );
}


void LIB_TREE::onPreselect()
{
    if( m_details_ctrl )
    {
        int    unit = 0;
        LIB_ID id = GetSelectedLibId( &unit );

        if( id.IsValid() )
            m_details_ctrl->SetPage( m_adapter->GenerateInfo( id, unit ) );
        else
            m_details_ctrl->SetPage( wxEmptyString );
    }

    if( m_selectedHandler )
        m_selectedHandler();

    sendEventToParents( EVT_LIBITEM_SELECTED );
}


void LIB_TREE::sendEventToParents( wxEventType aType )
{
    wxCommandEvent event( aType );
    event.SetEventObject( this );

    for( QWidget* widget = parentWidget(); widget; widget = widget->parentWidget() )
    {
        if( wxWindow* window = wxFindWindowFromQtCompat( widget ) )
        {
            if( window->ProcessEvent( event ) )
                return;
        }

        if( widget->isWindow() )
            return;
    }
}


wxDEFINE_EVENT( EVT_LIBITEM_SELECTED, wxCommandEvent );
wxDEFINE_EVENT( EVT_LIBITEM_CHOSEN, wxCommandEvent );


void LIB_TREE::onItemContextMenu( const QPoint& aPos )
{
    m_previewDisabled = true;

    // Select the item under the cursor before showing the context menu
    QModelIndex item = m_tree_ctrl->indexAt( aPos );

    if( item.isValid() )
    {
        m_tree_ctrl->setFocus();

        if( !m_tree_ctrl->selectionModel()->isRowSelected( item.row(), item.parent() ) )
        {
            m_tree_ctrl->setCurrentIndex( item );
            m_tree_ctrl->selectionModel()->select( item, QItemSelectionModel::ClearAndSelect
                                                                 | QItemSelectionModel::Rows );
        }
    }

    if( TOOL_INTERACTIVE* tool = m_adapter->GetContextMenuTool() )
    {
        tool->Activate();
        tool->GetManager()->VetoContextMenuMouseWarp();
        tool->GetToolMenu().ShowContextMenu();

        TOOL_EVENT evt( TC_MOUSE, TA_MOUSE_CLICK, BUT_RIGHT );
        tool->GetManager()->DispatchContextMenu( evt );
    }
    else
    {
        LIB_TREE_NODE* current = GetCurrentTreeNode();

        if( current && current->m_Type == LIB_TREE_NODE::TYPE::LIBRARY
            && m_adapter->CanPinLibraries() )
        {
            ACTION_MENU menu( true, nullptr );

            if( current->m_Pinned )
            {
                menu.Add( ACTIONS::unpinLibrary );

                if( menu.exec( QCursor::pos() ) )
                    m_adapter->UnpinLibrary( current );
            }
            else
            {
                menu.Add( ACTIONS::pinLibrary );

                if( menu.exec( QCursor::pos() ) )
                    m_adapter->PinLibrary( current );
            }
        }
    }

    m_previewDisabled = false;
}


void LIB_TREE::onHeaderContextMenu( const QPoint& aPos )
{
    m_previewDisabled = true;

    // The columns shown, in a menu (EDA_REORDERABLE_LIST_DIALOG of the wxWidgets build)
    QMenu                 menu( this );
    std::vector<wxString> shown = m_adapter->GetShownColumns();

    for( const wxString& column : m_adapter->GetAvailableColumns() )
    {
        QAction* action = menu.addAction( ToQString( wxGetTranslation( column ) ) );
        action->setCheckable( true );
        action->setChecked( alg::contains( shown, column ) );

        // The name column is always shown
        if( column == wxT( "Item" ) )
            action->setEnabled( false );

        QObject::connect( action, &QAction::toggled, this,
                [this, column]( bool aChecked )
                {
                    std::vector<wxString> columns = m_adapter->GetShownColumns();

                    if( aChecked && !alg::contains( columns, column ) )
                        columns.push_back( column );
                    else if( !aChecked )
                        std::erase( columns, column );

                    m_adapter->SetShownColumns( columns );
                    Regenerate( true );
                } );
    }

    menu.exec( m_tree_ctrl->header()->mapToGlobal( aPos ) );

    m_previewDisabled = false;
}

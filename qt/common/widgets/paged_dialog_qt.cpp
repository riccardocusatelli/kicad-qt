/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014 John Beard, john.j.beard@gmail.com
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

/**
 * @file paged_dialog_qt.cpp
 * PAGED_DIALOG with Qt (common/widgets/paged_dialog.cpp with wxWidgets): the dialogs of pages in
 * a tree (the preferences, the board setup...), on the WX_TREEBOOK of the compatibility layer.
 * The pages are the panels of KiCad, unchanged.
 */

#include <widgets/paged_dialog.h>
#include <wx/grid.h>
#include <wx/tokenzr.h>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QScreen>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QTreeWidget>

#include <core/ki_assert.h>
#include <launch_ext.h>
#include <pgm_base.h>
#include <project.h>
#include <scoped_set_reset.h>
#include <settings/common_settings.h>
#include <settings/common_settings_internals.h>
#include <string_utils.h>
#include <paths.h>
#include <widgets/resettable_panel.h>
#include <widgets/ui_common.h>
#include <widgets/wx_infobar.h>
#include <widgets/wx_panel.h>
#include <widgets/wx_treebook.h>

#include <qt_strings.h>

// Maps from dialogTitle <-> pageTitle for keeping track of last-selected pages.
// This is not a simple page index because some dialogs have dynamic page sets.
static std::map<wxString, wxString> g_lastPage;
static std::map<wxString, wxString> g_lastParentPage;

// Only pages explicitly opted in by their dialog may reuse labels from another instance.
// One entry per dialog, holding the identity its labels were read from so that opening a
// different project replaces them instead of adding to the map for the rest of the session.
struct SEARCH_LABEL_CACHE
{
    wxString                                  identity;
    std::map<wxString, std::vector<wxString>> labels;
};

static std::map<wxString, SEARCH_LABEL_CACHE> s_searchLabels;


// Controls are rebuilt while the dialog is open, so forget the ones already destroyed
static void pruneDestroyed( std::vector<wxWeakRef<wxWindow>>& aWindows )
{
    std::erase_if( aWindows,
                   []( const wxWeakRef<wxWindow>& aRef )
                   {
                       return !aRef.get();
                   } );
}


/// Keeps the focus where it is while pages are made and selected, with the selection of a field.
class FOCUS_KEEPER
{
public:
    FOCUS_KEEPER() : m_focus( QApplication::focusWidget() ) {}

    bool IsIn( const QWidget* aParent ) const
    {
        return m_focus && ( m_focus == aParent || aParent->isAncestorOf( m_focus ) );
    }

    void Restore()
    {
        // OtherFocusReason: a field selects all its text only with the focus of the Tab key
        if( m_focus && QApplication::focusWidget() != m_focus )
            m_focus->setFocus( Qt::OtherFocusReason );
    }

private:
    QPointer<QWidget> m_focus;
};


/// The keys of the search field, before the field and the dialog.
class SEARCH_KEY_FILTER : public QObject
{
public:
    SEARCH_KEY_FILTER( QWidget* aField, std::function<bool( int )> aHandler ) :
            QObject( aField ),
            m_handler( std::move( aHandler ) )
    {
        aField->installEventFilter( this );
    }

    bool eventFilter( QObject* aObject, QEvent* aEvent ) override
    {
        return aEvent->type() == QEvent::KeyPress
               && m_handler( static_cast<QKeyEvent*>( aEvent )->key() );
    }

private:
    std::function<bool( int )> m_handler;
};


/**
 * Fit a paged dialog to its page, as wxWidgets: the minimum size is the best size, within the
 * screen, and the dialog grows to it.
 */
static void fitPagedDialog( QWidget* aDialog )
{
    if( QLayout* layout = aDialog->layout() )
        layout->activate();

    QSize hint = aDialog->sizeHint().expandedTo( aDialog->minimumSizeHint() );
    hint = hint.expandedTo( QSize( 600, 500 ) ).boundedTo( QSize( 1500, 900 ) );

    if( QScreen* screen = aDialog->screen() )
    {
        QRect area = screen->availableGeometry();
        hint = hint.boundedTo( QSize( std::max( 0, area.width() - 40 ),
                                      std::max( 0, area.height() - 80 ) ) );
    }

    // The dialog only grows: the sizes of the pages already shown stay
    hint = hint.expandedTo( aDialog->minimumSize() );

    if( hint != aDialog->minimumSize() )
        aDialog->setMinimumSize( hint );

    if( aDialog->width() < hint.width() || aDialog->height() < hint.height() )
        aDialog->resize( aDialog->size().expandedTo( hint ) );
}


/**
 * The sizes of the content of a page reach the dialog later than its page change (the layouts
 * take them through their events, the content of a page is sized when it is shown): the dialog
 * fits its page again after the requests of its layout.
 */
class FIT_FILTER : public QObject
{
public:
    FIT_FILTER( QWidget* aDialog, std::function<void()> aPaletteChanged ) :
            QObject( aDialog ),
            m_dialog( aDialog ),
            m_paletteChanged( std::move( aPaletteChanged ) )
    {
    }

    bool eventFilter( QObject* aObject, QEvent* aEvent ) override
    {
        if( aObject == m_dialog && aEvent->type() == QEvent::LayoutRequest && !m_pending )
        {
            // After the layout has handled the request
            m_pending = true;

            QTimer::singleShot( 0, this,
                                [this]()
                                {
                                    m_pending = false;
                                    fitPagedDialog( m_dialog );
                                } );
        }
        else if( aObject == m_dialog && aEvent->type() == QEvent::PaletteChange )
        {
            // The faded pages hold a colour of the theme: after the tree has its new one
            QTimer::singleShot( 0, this, m_paletteChanged );
        }

        return false;
    }

private:
    QWidget*              m_dialog;
    std::function<void()> m_paletteChanged;
    bool                  m_pending = false;
};


PAGED_DIALOG::PAGED_DIALOG( wxWindow* aParent, const wxString& aTitle, bool aShowReset,
                            bool aShowOpenFolder, const wxString& aAuxiliaryAction,
                            const wxSize& aInitialSize ) :
        DIALOG_SHIM( aParent, aTitle ),
        m_auxiliaryButton( nullptr ),
        m_resetButton( nullptr ),
        m_openPrefsDirButton( nullptr ),
        m_title( aTitle ),
        m_searchCtrl( nullptr )
{
    wxBoxSizer* mainSizer = new wxBoxSizer( wxVERTICAL );
    setLayout( mainSizer );

    m_infoBar = new WX_INFOBAR( this );
    mainSizer->Add( m_infoBar, 0, wxEXPAND, 0 );

    WX_PANEL* treebookPanel = new WX_PANEL( this );
    treebookPanel->SetBorders( false, false, false, true );
    QVBoxLayout* treebookSizer = new QVBoxLayout( treebookPanel );
    treebookSizer->setContentsMargins( 0, 0, 0, 2 );

    m_searchCtrl = new wxSearchCtrl( treebookPanel, wxID_ANY );
    m_searchCtrl->ShowCancelButton( true );
    m_searchCtrl->SetDescriptiveText( _( "Search settings" ) );

    // The query is navigation state, not a setting
    ExcludeFromControlUndoRedo( m_searchCtrl );
    OptOut( m_searchCtrl );

    // As wide as the tree, below (finishInitialization)
    QHBoxLayout* searchSizer = new QHBoxLayout();
    searchSizer->setContentsMargins( 4, 4, 0, 4 );
    searchSizer->addWidget( m_searchCtrl );
    searchSizer->addStretch( 1 );
    treebookSizer->addLayout( searchSizer );

    m_treebook = new WX_TREEBOOK( treebookPanel, wxID_ANY );
    m_treebook->SetFont( KIUI::GetControlFont( this ) );
    m_treebook->GetTreeCtrl()->setFrameShape( QFrame::NoFrame );

    treebookSizer->addWidget( m_treebook, 1 );
    mainSizer->Add( treebookPanel, 1, wxEXPAND, 0 );

    m_buttonsSizer = new wxBoxSizer( wxHORIZONTAL );

    if( aShowReset )
    {
        m_resetButton = new wxButton( this, wxID_ANY, _( "Reset to Defaults" ) );
        m_buttonsSizer->Add( m_resetButton, 0, wxALIGN_CENTER_VERTICAL );
    }

    if( aShowOpenFolder )
    {
#ifdef __APPLE__
        m_openPrefsDirButton = new wxButton( this, wxID_ANY, _( "Reveal Preferences in Finder" ) );
#else
        m_openPrefsDirButton = new wxButton( this, wxID_ANY, _( "Open Preferences Directory" ) );
#endif
        m_buttonsSizer->Add( m_openPrefsDirButton, 0, wxALIGN_CENTER_VERTICAL );
    }

    if( !aAuxiliaryAction.IsEmpty() )
    {
        m_auxiliaryButton = new wxButton( this, wxID_ANY, aAuxiliaryAction );
        m_buttonsSizer->Add( m_auxiliaryButton, 0, wxALIGN_CENTER_VERTICAL );
    }

    m_buttonsSizer->AddStretchSpacer();

    wxStdDialogButtonSizer* sdbSizer = new wxStdDialogButtonSizer( this );
    sdbSizer->AddStandardButton( QDialogButtonBox::Ok, wxID_OK );
    sdbSizer->AddStandardButton( QDialogButtonBox::Cancel, wxID_CANCEL );

    m_buttonsSizer->Add( sdbSizer, 1 );
    mainSizer->Add( m_buttonsSizer, 0, wxEXPAND );

    SetupStandardButtons();

    // We normally save the dialog size and position based on its class-name.  This class
    // substitutes the title so that each distinctly-titled dialog can have its own saved
    // size and position.
    m_hash_key = TO_UTF8( aTitle );

    if( aInitialSize.x > 0 && aInitialSize.y > 0 )
        resize( aInitialSize.x, aInitialSize.y );

    if( m_auxiliaryButton )
        m_auxiliaryButton->Bind( wxEVT_COMMAND_BUTTON_CLICKED, &PAGED_DIALOG::onAuxiliaryAction, this );

    if( m_resetButton )
        m_resetButton->Bind( wxEVT_COMMAND_BUTTON_CLICKED, &PAGED_DIALOG::onResetButton, this );

    if( m_openPrefsDirButton )
        m_openPrefsDirButton->Bind( wxEVT_COMMAND_BUTTON_CLICKED, &PAGED_DIALOG::onOpenPrefsDir, this );

    m_treebook->Bind( wxEVT_CHAR_HOOK, &PAGED_DIALOG::onCharHook, this );
    m_treebook->Bind( wxEVT_TREEBOOK_PAGE_CHANGED, &PAGED_DIALOG::onPageChanged, this );
    m_treebook->Bind( wxEVT_TREEBOOK_PAGE_CHANGING, &PAGED_DIALOG::onPageChanging, this );

    m_searchCtrl->Bind( wxEVT_TEXT, &PAGED_DIALOG::onSearchText, this );
    new SEARCH_KEY_FILTER( m_searchCtrl, [this]( int aKey ) { return onSearchKey( aKey ); } );

    // The pages are read between the events of the user, one at a time
    m_searchTimer = new QTimer( this );
    m_searchTimer->setInterval( 0 );

    QObject::connect( m_searchTimer, &QTimer::timeout, this,
                      [this]()
                      {
                          wxIdleEvent event;
                          onSearchIdle( event );

                          if( !m_indexingSearch )
                              m_searchTimer->stop();
                      } );

    installEventFilter( new FIT_FILTER( this, [this]() { refadeSearchMisses(); } ) );
}


static const wxString TREE_PATH_SEPARATOR = wxS( "  >  " );

static const char* COLLAPSED_NODES_KEY = "__collapsedNodes";


/// Return the pages that have children.
static std::set<size_t> treeNodes( const WX_TREEBOOK* aTreebook )
{
    std::set<size_t> nodes;

    for( size_t page = 0; page < aTreebook->GetPageCount(); ++page )
    {
        int parent = aTreebook->GetPageParent( page );

        if( parent != wxNOT_FOUND )
            nodes.insert( static_cast<size_t>( parent ) );
    }

    return nodes;
}


wxString PAGED_DIALOG::pagePath( size_t aPage ) const
{
    wxString path = m_treebook->GetPageText( aPage );

    for( int parent = m_treebook->GetPageParent( aPage ); parent != wxNOT_FOUND;
         parent = m_treebook->GetPageParent( static_cast<size_t>( parent ) ) )
    {
        path = m_treebook->GetPageText( static_cast<size_t>( parent ) ) + TREE_PATH_SEPARATOR + path;
    }

    return path;
}


std::set<wxString> PAGED_DIALOG::collapsedNodes() const
{
    std::set<wxString> collapsed;

    for( size_t node : treeNodes( m_treebook ) )
    {
        if( !m_treebook->IsNodeExpanded( node ) )
            collapsed.insert( pagePath( node ) );
    }

    return collapsed;
}


void PAGED_DIALOG::saveTreeExpansion() const
{
    COMMON_SETTINGS* settings = Pgm().GetCommonSettings();

    if( !settings )
        return;

    nlohmann::json collapsed = nlohmann::json::array();

    // Sections a search opened were not opened by the user
    for( const wxString& path : m_collapsedBeforeSearch.value_or( collapsedNodes() ) )
        collapsed.push_back( std::string( path.ToUTF8() ) );

    settings->CsInternals().m_dialogControlValues[dialogKey()][COLLAPSED_NODES_KEY] = collapsed;
}


void PAGED_DIALOG::restoreTreeExpansion( const std::set<wxString>& aCollapsed )
{
    std::set<int> openAncestors;

    // Collapsing the section holding the open page would select the section instead
    for( int parent = m_treebook->GetSelection(); parent != wxNOT_FOUND; )
    {
        parent = m_treebook->GetPageParent( static_cast<size_t>( parent ) );

        if( parent != wxNOT_FOUND )
            openAncestors.insert( parent );
    }

    for( size_t node : treeNodes( m_treebook ) )
    {
        if( aCollapsed.contains( pagePath( node ) ) && !openAncestors.contains( static_cast<int>( node ) ) )
            m_treebook->CollapseNode( node );
        else
            m_treebook->ExpandNode( node );
    }
}


void PAGED_DIALOG::loadTreeExpansion()
{
    COMMON_SETTINGS* settings = Pgm().GetCommonSettings();

    if( !settings )
        return;

    auto dialogIt = settings->CsInternals().m_dialogControlValues.find( dialogKey() );

    if( dialogIt == settings->CsInternals().m_dialogControlValues.end() )
        return;

    auto nodesIt = dialogIt->second.find( COLLAPSED_NODES_KEY );

    if( nodesIt == dialogIt->second.end() || !nodesIt->second.is_array() )
        return;

    std::set<wxString> collapsed;

    for( const nlohmann::json& entry : nodesIt->second )
    {
        if( entry.is_string() )
            collapsed.insert( wxString::FromUTF8( entry.get<std::string>() ) );
    }

    for( size_t node : treeNodes( m_treebook ) )
    {
        if( collapsed.contains( pagePath( node ) ) )
            m_treebook->CollapseNode( node );
    }
}


void PAGED_DIALOG::finishInitialization()
{
    for( size_t i = 1; i < m_treebook->GetPageCount(); ++i )
        m_macHack.push_back( true );

    // Room for the scrollbar of the tree
    QTreeWidget* tree = m_treebook->GetTreeCtrl();
    tree->resizeColumnToContents( 0 );
    tree->setMinimumWidth( tree->columnWidth( 0 ) + 40 );

    // The search field ends where the tree ends
    m_searchCtrl->setFixedWidth( std::max( 60, tree->minimumWidth() - 4 ) );
}


void PAGED_DIALOG::SetInitialPage( const wxString& aPage, const wxString& aParentPage )
{
    g_lastPage[ m_title ] = aPage;
    g_lastParentPage[ m_title ] = aParentPage;
}


wxWindow* PAGED_DIALOG::ShowPage( const wxString& aTitle )
{
    for( size_t i = 0; i < m_treebook->GetPageCount(); ++i )
    {
        if( m_treebook->GetPageText( i ) == aTitle )
        {
            m_treebook->SetSelection( i );

            // The change can be vetoed by the page being left, or redirected away from a branch
            if( m_treebook->GetSelection() != static_cast<int>( i ) )
                return nullptr;

            return m_treebook->GetResolvedPage( i );
        }
    }

    return nullptr;
}


PAGED_DIALOG::~PAGED_DIALOG()
{
    saveTreeExpansion();

    // Store the current parentPageTitle/pageTitle hierarchy so we can re-select it
    // next time.
    wxString lastPage = wxEmptyString;
    wxString lastParentPage = wxEmptyString;

    int selected = m_treebook->GetSelection();

    if( selected != wxNOT_FOUND )
    {
        lastPage = m_treebook->GetPageText( (unsigned) selected );

        int parent = m_treebook->GetPageParent( (unsigned) selected );

        if( parent != wxNOT_FOUND )
            lastParentPage = m_treebook->GetPageText( (unsigned) parent );
    }

    g_lastPage[ m_title ] = lastPage;
    g_lastParentPage[ m_title ] = lastParentPage;
}


bool PAGED_DIALOG::TransferDataToWindow()
{
    finishInitialization();

    if( !DIALOG_SHIM::TransferDataToWindow() )
        return false;

    loadTreeExpansion();

    // Search for a page matching the lastParentPageTitle/lastPageTitle hierarchy
    wxString lastPage = g_lastPage[ m_title ];
    wxString lastParentPage = g_lastParentPage[ m_title ];
    int lastPageIndex = wxNOT_FOUND;

    for( size_t i = 0; i < m_treebook->GetPageCount(); ++i )
    {
        if( m_treebook->GetPageText( i ) == lastPage )
        {
            if( lastParentPage.IsEmpty() )
            {
                lastPageIndex = i;
                break;
            }

            if( m_treebook->GetPageParent( i ) >= 0
                && m_treebook->GetPageText( (unsigned) m_treebook->GetPageParent( i ) ) == lastParentPage )
            {
                lastPageIndex = i;
                break;
            }
        }
    }

    lastPageIndex = std::max( 0, lastPageIndex );
    m_treebook->SetSelection( lastPageIndex );
    UpdateResetButton( lastPageIndex );

    return true;
}


bool PAGED_DIALOG::TransferDataFromWindow()
{
    return DIALOG_SHIM::TransferDataFromWindow();
}


PAGED_DIALOG* PAGED_DIALOG::GetDialog( wxWindow* aWindow )
{
    for( QWidget* parent = aWindow ? aWindow->GetHandle() : nullptr; parent;
         parent = parent->parentWidget() )
    {
        if( PAGED_DIALOG* parentDialog = dynamic_cast<PAGED_DIALOG*>( parent ) )
            return parentDialog;
    }

    return nullptr;
}


void PAGED_DIALOG::SetError( const wxString& aMessage, const wxString& aPageName, int aCtrlId,
                             int aRow, int aCol )
{
    SetError( aMessage, FindWindow( aPageName ), FindWindow( aCtrlId ), aRow, aCol );
}


void PAGED_DIALOG::SetError( const wxString& aMessage, wxWindow* aPage, wxWindow* aCtrl,
                             int aRow, int aCol )
{
    m_infoBar->ShowMessageFor( aMessage, 10000, wxICON_WARNING );

    if( wxTextCtrl* textCtrl = dynamic_cast<wxTextCtrl*>( aCtrl ) )
    {
        textCtrl->SetSelection( -1, -1 );
        textCtrl->SetFocus();
        return;
    }

    if( QPlainTextEdit* text = qobject_cast<QPlainTextEdit*>( aCtrl ? aCtrl->GetHandle() : nullptr ) )
    {
        if( aRow > 0 )
        {
            QTextCursor cursor( text->document()->findBlockByNumber( aRow - 1 ) );
            cursor.movePosition( QTextCursor::Right, QTextCursor::MoveAnchor, std::max( aCol - 1, 0 ) );
            text->setTextCursor( cursor );
        }

        text->setFocus();
        return;
    }

    if( wxGrid* grid = dynamic_cast<wxGrid*>( aCtrl ) )
    {
        grid->SetFocus();
        grid->MakeCellVisible( aRow, aCol );
        grid->SetGridCursor( aRow, aCol );
        grid->EnableCellEditControl( true );
        grid->ShowCellEditControl();
        return;
    }
}


void PAGED_DIALOG::UpdateResetButton( int aPage )
{
    wxWindow* panel = m_treebook->ResolvePage( aPage );
    wxPanel* resettable = dynamic_cast<wxPanel*>( panel );

    // Enable the reset button only if the page is re-settable
    if( m_resetButton )
    {
        if( resettable && ( resettable->GetWindowStyle() & wxRESETTABLE ) )
        {
            wxString name = m_treebook->GetPageText( aPage );
            name.Replace( wxT( "&" ), wxT( "&&" ) );

            m_resetButton->SetLabel( wxString::Format( _( "Reset %s to Defaults" ), name ) );
            m_resetButton->SetToolTip( resettable->GetHelpTextAtPoint( wxPoint( -INT_MAX, INT_MAX ),
                                                                       wxHelpEvent::Origin_Unknown ) );
            m_resetButton->Enable( true );
        }
        else
        {
            m_resetButton->SetLabel( _( "Reset to Defaults" ) );
            m_resetButton->SetToolTip( wxString() );
            m_resetButton->Enable( false );
        }
    }
}


void PAGED_DIALOG::onCharHook( wxKeyEvent& aEvent )
{
    QWidget* focus = QApplication::focusWidget();

    // The keys of the editable controls and of the lists are theirs
    if( qobject_cast<QLineEdit*>( focus ) || qobject_cast<QPlainTextEdit*>( focus )
            || qobject_cast<QAbstractItemView*>( focus ) )
    {
        aEvent.Skip();
        return;
    }

    if( aEvent.GetKeyCode() == WXK_UP )
    {
        int page = m_treebook->GetSelection();

        if( page >= 1 )
        {
            wxWindow* prevPage = m_treebook->GetPage( page - 1 );

            if( !prevPage || prevPage->GetChildren().empty() )
                m_treebook->SetSelection( std::max( page - 2, 0 ) );
            else
                m_treebook->SetSelection( page - 1 );
        }

        m_treebook->GetTreeCtrl()->setFocus();     // Don't allow preview canvas to steal gridFocus
    }
    else if( aEvent.GetKeyCode() == WXK_DOWN )
    {
        int page = m_treebook->GetSelection();

        m_treebook->SetSelection( std::min<int>( page + 1, m_treebook->GetPageCount() - 1 ) );

        m_treebook->GetTreeCtrl()->setFocus();     // Don't allow preview canvas to steal gridFocus
    }
    else
    {
        aEvent.Skip();
    }
}


void PAGED_DIALOG::onPageChanged( wxBookCtrlEvent& event )
{
    int sel = event.GetSelection();

    if( sel == wxNOT_FOUND )
        return;

    size_t page = static_cast<size_t>( sel );

    // Use the first sub-page when a tree level node is selected, but only if the node is
    // expanded.
    wxWindow* currentPage = m_treebook->GetCurrentPage();

    if( currentPage && currentPage->GetChildren().empty()
            && page + 1 < m_treebook->GetPageCount()
            && m_treebook->IsNodeExpanded( page ) )
    {
        m_treebook->ChangeSelection( ++page );
    }

    UpdateResetButton( page );

    // Make sure the dialog size is enough to fit the page content, within the screen.  A lazy
    // page is made now (as wxWidgets shows the page when it is selected, even in a dialog not
    // shown yet), and the layouts are activated: their sizes are the ones of the content.
    if( wxWindow* pageWindow = m_treebook->ResolvePage( page ) )
    {
        for( QLayout* layout : pageWindow->GetHandle()->findChildren<QLayout*>() )
            layout->activate();

        // The sizes cached by the layouts up to the dialog are the ones without the page
        for( QWidget* widget = pageWindow->GetHandle(); widget; widget = widget->parentWidget() )
        {
            if( QLayout* layout = widget->layout() )
                layout->invalidate();

            if( widget == this )
                break;
        }
    }

    // The dialog fits the page now; it grows again when the layouts take the sizes of the
    // content (FIT_FILTER)
    fitPagedDialog( this );

    // A page the user chose must not be left again when the last labels are read
    if( !m_selectingSearchMatch )
        m_pendingSearchAction = SEARCH_ACTION::REFRESH;

    // Refresh after derived page handlers have updated their project data.
    QTimer::singleShot( 0, this, [this]() { refreshSearch(); } );
}


void PAGED_DIALOG::onPageChanging( wxBookCtrlEvent& aEvent )
{
    int currentPage = aEvent.GetOldSelection();

    if( currentPage == wxNOT_FOUND )
        return;

    wxWindow* page = m_treebook->GetPage( currentPage );

    if( !page )
        return;

    // If there is a validation error on the current page, don't allow the page change.
    if( !wxValidateCompat( page ) || !wxTransferDataFromWindowCompat( page ) )
    {
        aEvent.Veto();
        return;
    }
}


void PAGED_DIALOG::onResetButton( wxCommandEvent& aEvent )
{
    int sel = m_treebook->GetSelection();

    if( sel == wxNOT_FOUND )
        return;

    // NB: dynamic_cast doesn't work over Kiway
    wxWindow* panel = m_treebook->ResolvePage( sel );

    if( wxPanel* resettable = dynamic_cast<wxPanel*>( panel ) )
    {
        wxCommandEvent resetCommand( wxEVT_COMMAND_BUTTON_CLICKED, ID_RESET_PANEL );
        resettable->ProcessWindowEvent( resetCommand );
    }
}


void PAGED_DIALOG::onOpenPrefsDir( wxCommandEvent& aEvent )
{
    wxString dir( PATHS::GetUserSettingsPath() );
    LaunchExternal( dir );
}


void PAGED_DIALOG::ExcludeFromSearchIndex( wxWindow* aWindow )
{
    if( PAGED_DIALOG* dialog = GetDialog( aWindow ) )
        dialog->excludeFromSearchIndex( aWindow );
}


void PAGED_DIALOG::excludeFromSearchIndex( wxWindow* aWindow )
{
    pruneDestroyed( m_searchExcludedControls );
    m_searchExcludedControls.emplace_back( aWindow );
    InvalidateSearchIndex( aWindow );
}


bool PAGED_DIALOG::isExcludedFromSearch( const wxWindow* aWindow ) const
{
    return std::ranges::any_of( m_searchExcludedControls,
                                [aWindow]( const wxWeakRef<wxWindow>& aRef )
                                {
                                    return aRef.get() == aWindow;
                                } );
}


void PAGED_DIALOG::ReuseSearchLabels( const wxString& aScope, const wxString& aIdentity,
                                      const std::set<size_t>& aPages )
{
    m_searchReuseScope = aScope;
    m_reusableSearchPaths.clear();

    SEARCH_LABEL_CACHE& cache = s_searchLabels[aScope];

    // Labels describe the project they were read from, so another one starts over rather than
    // reading the last one's wording.
    if( cache.identity != aIdentity )
    {
        cache.identity = aIdentity;
        cache.labels.clear();
    }

    // Kept as tree paths, not indices: a page added or moved later would leave an index
    // pointing at whatever took its place.
    for( size_t page : aPages )
    {
        KI_CHECK2_MSG( page < m_treebook->GetPageCount(), continue,
                      wxS( "ReuseSearchLabels() takes pages of a tree that is already built" ) );

        m_reusableSearchPaths.insert( pagePath( page ) );
    }
}


void PAGED_DIALOG::ExcludeBookTitlesFromSearchIndex( wxBookCtrlBase* aBook )
{
    if( PAGED_DIALOG* dialog = GetDialog( aBook ) )
        dialog->excludeBookTitlesFromSearchIndex( aBook );
}


void PAGED_DIALOG::excludeBookTitlesFromSearchIndex( wxBookCtrlBase* aBook )
{
    pruneDestroyed( m_searchExcludedBookTitles );
    m_searchExcludedBookTitles.emplace_back( aBook );
    InvalidateSearchIndex( aBook );
}


void PAGED_DIALOG::InvalidateSearchIndex( wxWindow* aWindow )
{
    if( PAGED_DIALOG* dialog = GetDialog( aWindow ) )
        dialog->invalidateSearchIndex( aWindow );
}


void PAGED_DIALOG::invalidateSearchIndex( wxWindow* aWindow )
{
    // A page under construction has not been read yet, and its labels are read once it is built
    if( m_treebook->IsBuildingPage() )
        return;

    for( size_t ii = 0; ii < m_treebook->GetPageCount(); ++ii )
    {
        wxWindow* page = m_treebook->GetPage( ii );

        if( page != aWindow && !page->IsDescendant( aWindow ) )
            continue;

        if( const wxString path = pagePath( ii ); m_reusableSearchPaths.contains( path ) )
            s_searchLabels[m_searchReuseScope].labels.erase( path );

        bool indexed = ii < m_searchLabelsPending.size() && !m_searchLabelsPending[ii];

        if( indexed )
        {
            m_searchIndex[ii] = { pageSearchTitle( ii ) };
            m_searchLabelsPending[ii] = true;
            QTimer::singleShot( 0, this, [this]() { refreshSearch(); } );
        }

        return;
    }
}


/// A text of a control as it is shown: without mnemonics and without the tags of a rich text.
static wxString shownText( const QString& aText )
{
    QString text = Qt::mightBeRichText( aText ) ? QTextDocumentFragment::fromHtml( aText ).toPlainText()
                                                : aText;

    static const QRegularExpression mnemonic( QStringLiteral( "&(.)" ) );

    return ToWxString( text.replace( mnemonic, QStringLiteral( "\\1" ) ) );
}


/// A control hidden by its page (all of them are hidden while the page itself is not shown).
static bool isHiddenByPage( const QWidget* aWidget )
{
    return aWidget->isHidden() && aWidget->testAttribute( Qt::WA_WState_ExplicitShowHide );
}


/// The pages of a book: they are hidden but the current one, and all of them are searched.
static std::optional<std::vector<QWidget*>> bookPages( QWidget* aWidget )
{
    std::vector<QWidget*> pages;

    if( QTabWidget* tabs = qobject_cast<QTabWidget*>( aWidget ) )
    {
        for( int ii = 0; ii < tabs->count(); ++ii )
            pages.push_back( tabs->widget( ii ) );

        return pages;
    }

    if( QStackedWidget* stack = qobject_cast<QStackedWidget*>( aWidget ) )
    {
        for( int ii = 0; ii < stack->count(); ++ii )
            pages.push_back( stack->widget( ii ) );

        return pages;
    }

    return std::nullopt;
}


/// The controls in a widget, without the windows (the popups) and the hidden ones.
static std::vector<QWidget*> shownChildren( QWidget* aWidget )
{
    std::vector<QWidget*> children;

    for( QObject* object : aWidget->children() )
    {
        QWidget* child = qobject_cast<QWidget*>( object );

        if( child && !child->isWindow() && !isHiddenByPage( child ) )
            children.push_back( child );
    }

    return children;
}


void PAGED_DIALOG::collectSearchText( wxWindow* aWindow, std::vector<wxString>& aTexts ) const
{
    collectSearchText( aWindow->GetHandle(), aTexts );
}


void PAGED_DIALOG::collectSearchText( QWidget* aWidget, std::vector<wxString>& aTexts ) const
{
    if( isExcludedFromSearch( wxWindowFromQt( aWidget ) ) )
        return;

    auto addText = [&aTexts]( const QString& aText )
    {
        if( !aText.isEmpty() )
            aTexts.push_back( shownText( aText ).Lower() );
    };

    if( std::optional<std::vector<QWidget*>> pages = bookPages( aWidget ) )
    {
        QTabWidget* tabs = qobject_cast<QTabWidget*>( aWidget );
        wxWindow*   book = wxWindowFromQt( aWidget );
        bool        titlesExcluded = std::ranges::any_of( m_searchExcludedBookTitles,
                                                   [book]( const wxWeakRef<wxWindow>& aRef )
                                                   {
                                                       return aRef.get() == book;
                                                   } );

        for( size_t ii = 0; ii < pages->size(); ++ii )
        {
            if( tabs && !titlesExcluded )
                addText( tabs->tabText( int( ii ) ) );

            collectSearchText( ( *pages )[ii], aTexts );
        }

        return;
    }

    if( wxGrid* grid = dynamic_cast<wxGrid*>( aWidget ) )
    {
        for( int col = 0; col < grid->GetNumberCols(); ++col )
            aTexts.push_back( grid->GetColLabelValue( col ).Lower() );

        return;
    }

    // The widgets in these controls are their own
    if( qobject_cast<QAbstractItemView*>( aWidget ) || qobject_cast<QComboBox*>( aWidget )
        || qobject_cast<QAbstractSpinBox*>( aWidget ) || qobject_cast<QLineEdit*>( aWidget ) )
    {
        return;
    }

    if( QLabel* label = qobject_cast<QLabel*>( aWidget ) )
        addText( label->text() );
    else if( QAbstractButton* button = qobject_cast<QAbstractButton*>( aWidget ) )
        addText( button->text() );
    else if( QGroupBox* box = qobject_cast<QGroupBox*>( aWidget ) )
        addText( box->title() );

    for( QWidget* child : shownChildren( aWidget ) )
        collectSearchText( child, aTexts );
}


/// The values and the choices of the controls in a widget.
static void appendSearchValues( QWidget* aWidget, std::vector<wxString>& aTerms, bool aIncludeValues )
{
    auto addText = [&aTerms]( const QString& aText )
    {
        if( !aText.isEmpty() )
            aTerms.push_back( ToWxString( aText ) );
    };

    if( std::optional<std::vector<QWidget*>> pages = bookPages( aWidget ) )
    {
        for( QWidget* page : *pages )
            appendSearchValues( page, aTerms, aIncludeValues );

        return;
    }

    if( wxGrid* grid = dynamic_cast<wxGrid*>( aWidget ) )
    {
        if( !aIncludeValues )
            return;

        for( int row = 0; row < grid->GetNumberRows(); ++row )
        {
            for( int col = 0; col < grid->GetNumberCols(); ++col )
                aTerms.push_back( grid->GetCellValue( row, col ) );
        }

        // The text being edited in a cell is not the value of the cell yet
        for( QLineEdit* editor : grid->findChildren<QLineEdit*>() )
        {
            if( editor->isVisible() )
                addText( editor->text() );
        }

        return;
    }

    if( QComboBox* combo = qobject_cast<QComboBox*>( aWidget ) )
    {
        for( int ii = 0; ii < combo->count(); ++ii )
            addText( combo->itemText( ii ) );

        if( aIncludeValues && combo->isEditable() )
            addText( combo->currentText() );

        return;
    }

    if( QListWidget* list = qobject_cast<QListWidget*>( aWidget ) )
    {
        for( int ii = 0; ii < list->count(); ++ii )
            addText( list->item( ii )->text() );

        return;
    }

    if( QAbstractSpinBox* spin = qobject_cast<QAbstractSpinBox*>( aWidget ) )
    {
        if( aIncludeValues )
            addText( spin->text() );

        return;
    }

    if( QLineEdit* line = qobject_cast<QLineEdit*>( aWidget ) )
    {
        if( aIncludeValues && line->echoMode() == QLineEdit::Normal )
            addText( line->text() );

        return;
    }

    if( QPlainTextEdit* text = qobject_cast<QPlainTextEdit*>( aWidget ) )
    {
        if( aIncludeValues )
            addText( text->toPlainText() );

        return;
    }

    if( qobject_cast<QAbstractItemView*>( aWidget ) )
        return;

    for( QWidget* child : shownChildren( aWidget ) )
        appendSearchValues( child, aTerms, aIncludeValues );
}


void PAGED_DIALOG::AppendControlSearchTerms( wxWindow* aWindow, std::vector<wxString>& aTerms,
                                             bool aIncludeValues )
{
    appendSearchValues( aWindow->GetHandle(), aTerms, aIncludeValues );
}


void PAGED_DIALOG::AppendSearchTerms( size_t aPage, std::vector<wxString>& aTerms ) const
{
    if( wxWindow* page = m_treebook->GetResolvedPage( aPage ) )
        AppendControlSearchTerms( page, aTerms );
}


void PAGED_DIALOG::ReplaceSearchTerm( std::vector<wxString>& aTerms, size_t aFirst, const wxString& aShown,
                                      const wxString& aCurrent )
{
    auto it = std::find( aTerms.begin() + aFirst, aTerms.end(), aShown );

    if( it != aTerms.end() )
        *it = aCurrent;
    else
        aTerms.push_back( aCurrent );
}


void PAGED_DIALOG::AppendTextVarSearchTerms( std::vector<wxString>& aTerms ) const
{
    for( const auto& [name, value] : Prj().GetTextVars() )
    {
        aTerms.push_back( name );
        aTerms.push_back( value );
    }
}


wxString PAGED_DIALOG::pageSearchTitle( size_t aPage ) const
{
    wxString title = m_treebook->GetPageText( aPage );
    int      parent = m_treebook->GetPageParent( aPage );

    // Lets "schematic colors" find the Colors page under Schematic Editor
    if( parent != wxNOT_FOUND )
        title = m_treebook->GetPageText( parent ) + wxS( " " ) + title;

    return title.Lower();
}


std::vector<wxString> PAGED_DIALOG::buildPageSearchIndex( size_t aPage )
{
    std::vector<wxString> texts;

    texts.push_back( pageSearchTitle( aPage ) );
    collectSearchText( m_treebook->ResolvePageForSearch( aPage ), texts );
    return texts;
}


void PAGED_DIALOG::indexPage( size_t aPage )
{
    m_searchIndex[aPage] = buildPageSearchIndex( aPage );
    m_searchLabelsPending[aPage] = false;

    if( const wxString path = pagePath( aPage ); m_reusableSearchPaths.contains( path ) )
        s_searchLabels[m_searchReuseScope].labels[path] = m_searchIndex[aPage];
}


void PAGED_DIALOG::onSearchIdle( wxIdleEvent& aEvent )
{
    aEvent.Skip();

    // A page build can yield, and indexing another page inside it would restore focus out of order
    if( !m_indexingSearch || m_indexingPage )
        return;

    auto missing = std::ranges::find( m_searchLabelsPending, true );

    if( missing != m_searchLabelsPending.end() )
    {
        size_t           page = std::distance( m_searchLabelsPending.begin(), missing );
        SCOPED_SET_RESET indexing( m_indexingPage, true );
        FOCUS_KEEPER     focus;
        bool             wasBuilt = m_treebook->GetResolvedPage( page ) != nullptr;

        // Build one page per event (of the timer) so input can be handled between page constructors.
        indexPage( page );

        // Keeping every page built can exhaust the GDI handles of a Windows process
        if( m_releaseIndexedPages && !wasBuilt && !m_treebook->IsPageActive( page ) )
        {
            std::vector<wxString>& values = m_releasedPageValues[page];

            values.clear();
            AppendSearchTerms( page, values );

            for( wxString& value : values )
                value.MakeLower();

            m_treebook->ReleasePageBuiltForSearch( page );
        }

        focus.Restore();
    }

    if( std::ranges::find( m_searchLabelsPending, true ) != m_searchLabelsPending.end() )
    {
        aEvent.RequestMore();
        return;
    }

    m_indexingSearch = false;
    updateSearch( m_pendingSearchAction );
}


/// Bold for the pages found, faded for the others, plain without a search.
static void markSearchMatch( QTreeWidgetItem* aItem, std::optional<bool> aMatch )
{
    QVariant font;
    QVariant colour;

    if( aMatch && *aMatch )
    {
        QFont bold = aItem->treeWidget()->font();
        bold.setBold( true );
        font = bold;
    }
    else if( aMatch )
    {
        colour = aItem->treeWidget()->palette().brush( QPalette::Disabled, QPalette::Text );
    }

    aItem->setData( 0, Qt::FontRole, font );
    aItem->setData( 0, Qt::ForegroundRole, colour );
}


int PAGED_DIALOG::applySearch()
{
    size_t                count = m_treebook->GetPageCount();
    std::vector<wxString> terms;
    wxStringTokenizer     tokenizer( m_searchCtrl->GetValue().Lower(), wxS( " \t" ) );

    while( tokenizer.HasMoreTokens() )
        terms.push_back( tokenizer.GetNextToken() );

    if( terms.empty() )
    {
        m_indexingSearch = false;

        for( size_t ii = 0; ii < count; ++ii )
        {
            markSearchMatch( m_treebook->GetPageItemCompat( ii ), std::nullopt );
        }

        if( m_collapsedBeforeSearch )
        {
            restoreTreeExpansion( *m_collapsedBeforeSearch );
            m_collapsedBeforeSearch.reset();
        }

        return wxNOT_FOUND;
    }

    if( !m_collapsedBeforeSearch )
        m_collapsedBeforeSearch = collapsedNodes();

    if( m_searchIndex.size() != count )
    {
        m_searchIndex.clear();
        m_searchIndex.resize( count );
        m_releasedPageValues.clear();
        m_releasedPageValues.resize( count );

        m_searchLabelsPending.assign( count, true );

        for( size_t page = 0; page < count; ++page )
        {
            const wxString path = pagePath( page );

            if( !m_reusableSearchPaths.contains( path ) )
                continue;

            auto cached = s_searchLabels[m_searchReuseScope].labels.find( path );

            if( cached != s_searchLabels[m_searchReuseScope].labels.end() )
            {
                m_searchIndex[page] = cached->second;
                m_searchLabelsPending[page] = false;
            }
        }

        // Built pages are cheap to read, and reading the open page now keeps it from being left
        // on the first key only because its labels were not read yet
        for( size_t page = 0; page < count; ++page )
        {
            if( m_searchLabelsPending[page] && m_treebook->GetResolvedPage( page ) )
                indexPage( page );
        }

        // Seeding each page with its own title answers the first keystroke before any page is read
        for( size_t page = 0; page < count; ++page )
        {
            if( m_searchLabelsPending[page] )
                m_searchIndex[page].push_back( pageSearchTitle( page ) );
        }
    }

    if( std::ranges::find( m_searchLabelsPending, true ) != m_searchLabelsPending.end() )
    {
        m_indexingSearch = true;
        m_searchTimer->start();
    }

    BeginSearchPass();

    std::vector<bool> matches( count, false );
    std::vector<bool> found( terms.size(), false );

    auto takeTerms = [&]( const wxString& aText )
    {
        for( size_t jj = 0; jj < terms.size(); ++jj )
        {
            if( !found[jj] && aText.Contains( terms[jj] ) )
                found[jj] = true;
        }
    };

    auto foundEveryTerm = [&]()
    {
        return std::ranges::find( found, false ) == found.end();
    };

    for( size_t ii = 0; ii < count; ++ii )
    {
        // A page matches when every word is found somewhere on it. Testing each label for the
        // whole query would miss words that are both on the page but in different labels.
        std::fill( found.begin(), found.end(), false );

        for( const wxString& text : m_searchIndex[ii] )
            takeTerms( text );

        // A page still waiting for its labels is matched on its title alone. Reading its
        // values here would build it, which is what the idle pass exists to spread out.
        if( !foundEveryTerm() && !m_searchLabelsPending[ii] )
        {
            // Project values can change after the label index is built.
            std::vector<wxString> live;

            AppendSearchTerms( ii, live );

            for( const wxString& term : live )
                takeTerms( term.Lower() );

            if( !m_treebook->GetResolvedPage( ii ) )
            {
                for( const wxString& value : m_releasedPageValues[ii] )
                    takeTerms( value );
            }
        }

        matches[ii] = foundEveryTerm();
    }

    for( size_t ii = 0; ii < count; ++ii )
    {
        if( !matches[ii] )
            continue;

        for( int parent = m_treebook->GetPageParent( ii ); parent != wxNOT_FOUND;
             parent = m_treebook->GetPageParent( parent ) )
        {
            matches[parent] = true;
            m_treebook->ExpandNode( parent );
        }
    }

    int current = m_treebook->GetSelection();
    int target = wxNOT_FOUND;

    for( size_t ii = 0; ii < count; ++ii )
    {
        markSearchMatch( m_treebook->GetPageItemCompat( ii ), matches[ii] );

        // Keep the current match selected and skip empty category pages.
        if( matches[ii] && ( m_treebook->IsLazyPage( ii ) || !m_treebook->GetPage( ii )->GetChildren().empty() )
            && ( target == wxNOT_FOUND || static_cast<int>( ii ) == current ) )
        {
            target = static_cast<int>( ii );
        }
    }

    return target;
}


void PAGED_DIALOG::refadeSearchMisses()
{
    for( size_t ii = 0; ii < m_treebook->GetPageCount(); ++ii )
    {
        QTreeWidgetItem* item = m_treebook->GetPageItemCompat( ii );

        if( item->data( 0, Qt::ForegroundRole ).isValid() )
            markSearchMatch( item, false );
    }
}


void PAGED_DIALOG::refreshSearch()
{
    if( !m_searchCtrl->IsEmpty() )
        updateSearch( SEARCH_ACTION::REFRESH );
}


void PAGED_DIALOG::onSearchText( wxCommandEvent& aEvent )
{
    aEvent.Skip();
    updateSearch( SEARCH_ACTION::SELECT_PAGE );
}


void PAGED_DIALOG::updateSearch( SEARCH_ACTION aAction )
{
    FOCUS_KEEPER focus;
    int          target = applySearch();

    // Pages still being read can match later, so the query acts again once they are all read
    if( !m_indexingSearch )
        m_pendingSearchAction = SEARCH_ACTION::REFRESH;
    else if( aAction != SEARCH_ACTION::REFRESH )
        m_pendingSearchAction = aAction;

    if( aAction != SEARCH_ACTION::REFRESH && target != wxNOT_FOUND && target != m_treebook->GetSelection() )
    {
        SCOPED_SET_RESET selecting( m_selectingSearchMatch, true );
        m_treebook->SetSelection( target );
    }

    if( aAction == SEARCH_ACTION::FOCUS_TREE && target != wxNOT_FOUND && target == m_treebook->GetSelection() )
    {
        m_treebook->GetTreeCtrl()->setFocus();
        return;
    }

    // Page construction can move focus. Keep focus on any error that prevents a page change.
    bool vetoed = target != wxNOT_FOUND && target != m_treebook->GetSelection();

    if( focus.IsIn( m_searchCtrl ) && !vetoed )
        focus.Restore();
}


bool PAGED_DIALOG::onSearchKey( int aKey )
{
    switch( aKey )
    {
    case Qt::Key_Escape:
        // The first Escape clears the search, the next one closes the dialog
        if( m_searchCtrl->text().isEmpty() )
            return false;

        m_searchCtrl->clear();
        return true;

    case Qt::Key_Return:
    case Qt::Key_Enter:
        // Not the default button of the dialog
        updateSearch( SEARCH_ACTION::FOCUS_TREE );
        return true;

    default:
        return false;
    }
}


void PAGED_DIALOG::fitToCurrentPage()
{
    Layout();
}


bool PAGED_DIALOG::showHistoryControl( wxWindow* aCtrl )
{
    for( size_t ii = 0; ii < m_treebook->GetPageCount(); ++ii )
    {
        wxWindow* page = m_treebook->GetResolvedPage( ii );

        if( !page || ( page != aCtrl && !page->IsDescendant( aCtrl ) ) )
            continue;

        if( static_cast<int>( ii ) != m_treebook->GetSelection() )
            m_treebook->SetSelection( ii );

        // Leaving the open page can be refused
        return static_cast<int>( ii ) == m_treebook->GetSelection();
    }

    return true;
}

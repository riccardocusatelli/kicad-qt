/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2017 Chris Pavlina <pavlina.chris@gmail.com>
 * Copyright (C) 2014 Henner Zeller <h.zeller@acm.org>
 * Copyright (C) 2023 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file lib_tree_model_adapter_wx.cpp
 * LIB_TREE_MODEL_ADAPTER as the wxDataViewModel of the wxDataViewCtrl of a LIB_TREE: its items,
 * its columns and their renderer, the expanded libraries (the Qt build has its own version).
 * What the adapter does is in lib_tree_model_adapter.cpp.
 */

#include <eda_base_frame.h>
#include <kiplatform/ui.h>
#include <lib_tree_model_adapter.h>
#include <settings/app_settings.h>
#include <widgets/ui_common.h>
#include <widgets/wx_dataviewctrl.h>
#include <wx/wupdlock.h>
#include <wx/settings.h>
#include <wx/dc.h>
#include <core/ki_assert.h>


static const int kDataViewIndent = 20;


class LIB_TREE_RENDERER : public wxDataViewCustomRenderer
{
public:
    LIB_TREE_RENDERER() :
            m_canvasItem( false )
    {}

    wxSize GetSize() const override
    {
        wxSize size( GetOwner()->GetWidth(), GetTextExtent( m_text ).y + 2 );

#if defined( __WXGTK__ ) && !wxCHECK_VERSION( 3, 2, 7 )
        // Somehow returning 0 or negative width prevents the returned height from
        // being taken into account at all, even if we return strictly positive
        // width from later calls to GetSize(), meaning that it's enough to return
        // 0 from it once to completely break the layout for the entire lifetime of
        // the control.
        //
        // As this is completely unexpected, forcefully prevent this from happening
        size.IncTo( wxSize( 1, 1 ) );
#endif

        return size;
    }

    bool GetValue( wxVariant& aValue ) const override
    {
        aValue = m_text;
        return true;
    }

    bool SetValue( const wxVariant& aValue ) override
    {
        m_text = aValue.GetString();
        return true;
    }

    void SetAttr( const wxDataViewItemAttr& aAttr ) override
    {
        // Use strikethrough as a proxy for is-canvas-item
        m_canvasItem = aAttr.GetStrikethrough();

        wxDataViewItemAttr realAttr = aAttr;
        realAttr.SetStrikethrough( false );

        wxDataViewCustomRenderer::SetAttr( realAttr );
    }

    bool Render( wxRect aRect, wxDC *dc, int aState ) override
    {
        RenderBackground( dc, aRect );

        if( m_canvasItem )
        {
            wxPoint points[6];
            points[0] = aRect.GetTopLeft();
            points[1] = aRect.GetTopRight() + wxPoint( -4, 0 );
            points[2] = aRect.GetTopRight() + wxPoint( 0, aRect.GetHeight() / 2 );
            points[3] = aRect.GetBottomRight() + wxPoint( -4, 1 );
            points[4] = aRect.GetBottomLeft() + wxPoint( 0, 1 );
            points[5] = aRect.GetTopLeft();

            dc->SetPen( KIPLATFORM::UI::IsDarkTheme() ? *wxWHITE_PEN : *wxBLACK_PEN );
            dc->DrawLines( 6, points );
        }

        aRect.Deflate( 1 );

#ifdef __WXOSX__
        // We should be able to pass wxDATAVIEW_CELL_SELECTED into RenderText() and have it do
        // the right thing -- but it picks wxSYS_COLOUR_HIGHLIGHTTEXT on MacOS (instead
        // of wxSYS_COLOUR_LISTBOXHIGHLIGHTTEXT).
        if( aState & wxDATAVIEW_CELL_SELECTED )
            dc->SetTextForeground( wxSystemSettings::GetColour( wxSYS_COLOUR_LISTBOXHIGHLIGHTTEXT ) );

        RenderText( m_text, 0, aRect, dc, 0 );
#else
        RenderText( m_text, 0, aRect, dc, aState );
#endif
        return true;
    }

private:
    bool     m_canvasItem;
    wxString m_text;
};


wxDataViewItem LIB_TREE_MODEL_ADAPTER::ToItem( const LIB_TREE_NODE* aNode )
{
    return wxDataViewItem( const_cast<void*>( static_cast<void const*>( aNode ) ) );
}


LIB_TREE_NODE* LIB_TREE_MODEL_ADAPTER::ToNode( wxDataViewItem aItem )
{
    return static_cast<LIB_TREE_NODE*>( aItem.GetID() );
}


std::vector<wxString> LIB_TREE_MODEL_ADAPTER::GetOpenLibs() const
{
    std::vector<wxString> openLibs;
    wxDataViewItem        rootItem( nullptr );
    wxDataViewItemArray   children;

    GetChildren( rootItem, children );

    for( const wxDataViewItem& child : children )
    {
        if( m_widget->IsExpanded( child ) )
            openLibs.emplace_back( ToNode( child )->m_LibId.GetLibNickname().wx_str() );
    }

    return openLibs;
}


void LIB_TREE_MODEL_ADAPTER::OpenLibs( const std::vector<wxString>& aLibs )
{
    wxWindowUpdateLocker updateLock( m_widget );

    for( const wxString& lib : aLibs )
    {
        wxDataViewItem item = FindItem( LIB_ID( lib, wxEmptyString ) );

        if( item.IsOk() )
            m_widget->Expand( item );
    }
}


void LIB_TREE_MODEL_ADAPTER::SaveSettings()
{
    if( m_widget )
    {
        m_cfg.columns = GetShownColumns();
        m_cfg.column_widths.clear();

        for( const std::pair<const wxString, wxDataViewColumn*>& pair : m_colNameMap )
        {
            if( !pair.second )
                continue;

            int width = KIPLATFORM::UI::GetColumnWidth( pair.second ) - redrawNudge( pair.first );

            if( IsValidColumnWidth( width ) )
                m_cfg.column_widths[pair.first] = width;
        }

        m_cfg.open_libs = GetOpenLibs();
    }
}


void LIB_TREE_MODEL_ADAPTER::UpdateSearchString( const wxString& aSearch, bool aState )
{
    const LIB_TREE_NODE* firstMatch = nullptr;

    {
        wxWindowUpdateLocker updateLock( m_widget );

        // Even with the updateLock, wxWidgets sometimes ties its knickers in a knot trying to
        // run a wxdataview_selection_changed_callback() on a row that has been deleted.
        // https://bugs.launchpad.net/kicad/+bug/1756255
        m_widget->UnselectAll();

        // This collapse is required before the call to "Freeze()" below.  Once Freeze()
        // is called, GetParent() will return nullptr.  While this works for some calls, it
        // segfaults when we have any expanded elements b/c the sub units in the tree don't
        // have explicit references that are maintained over a search
        // The tree will be expanded again below when we get our matches
        //
        // Also note that this cannot happen when we have deleted a symbol as GTK will also
        // iterate over the tree in this case and find a symbol that has an invalid link
        // and crash https://gitlab.com/kicad/code/kicad/-/issues/6910
        if( !aState && !aSearch.IsNull() && m_tree.m_Children.size() )
        {
            for( std::unique_ptr<LIB_TREE_NODE>& child: m_tree.m_Children )
                m_widget->Collapse( wxDataViewItem( &*child ) );
        }

        // Drop any pending scroll target before BeforeReset/AfterReset tears down the rows
        // it points at.  See KIPLATFORM::UI::CancelPendingScroll and #24433.
        KIPLATFORM::UI::CancelPendingScroll( m_widget );

        // DO NOT REMOVE THE FREEZE/THAW. This freeze/thaw is a flag for this model adapter
        // that tells it when it shouldn't trust any of the data in the model. When set, it will
        // not return invalid data to the UI, since this invalid data can cause crashes.
        // This is different than the update locker, which locks the UI aspects only.
        Freeze();
        BeforeReset();

        scoreAndSortNodes( aSearch );

        // AfterReset rebuilds the view from GetParent(), which reports no parents while frozen
        Thaw();
        AfterReset();

        // Move showResults inside the update locker to ensure all tree manipulation
        // (including ExpandAncestors) happens while the window is frozen. This prevents
        // GTK from rendering stale cached cell data during partial updates.
        // https://gitlab.com/kicad/code/kicad/-/issues/18407
        firstMatch = showResults();
    }

#ifdef __WXGTK__
    // Ensure the control is repainted with the updated data.  Without an explicit
    // refresh the Gtk port can display stale rows until the user interacts with
    // them, leading to mismatched tree contents.
    m_widget->Refresh();
    m_widget->Update();

    // This causes crashes on Linux.  Until someone can figure out why, please leave this commented
    // out.
    // wxSafeYield();
#endif

    if( firstMatch )
    {
        wxDataViewItem item = ToItem( firstMatch );
        m_widget->Select( item );

        // Make sure the *parent* item is visible. The selected item is the first (shown) child
        // of the parent. So it's always right below the parent, and this way the user can also
        // see what library the selected part belongs to, without having a case where the selection
        // is off the screen (unless the window is a single row high, which is unlikely).
        //
        // This also happens to circumvent https://bugs.launchpad.net/kicad/+bug/1804400 which
        // appears to be a GTK+3 bug.
        EnsureVisibleIfEnabled( m_widget, GetParent( item ) );
        EnsureVisibleIfEnabled( m_widget, item );
    }
}


void LIB_TREE_MODEL_ADAPTER::AttachTo( wxDataViewCtrl* aDataViewCtrl )
{
    m_widget = aDataViewCtrl;
    aDataViewCtrl->SetIndent( kDataViewIndent );
    aDataViewCtrl->AssociateModel( this );
    recreateColumns();
}


void LIB_TREE_MODEL_ADAPTER::recreateColumns()
{
    m_widget->ClearColumns();

    m_columns.clear();
    m_colIdxMap.clear();
    m_colNameMap.clear();
    m_redrawNudge.clear();

    // The Item column is always shown
    doAddColumn( wxT( "Item" ) );
    createMissingColumns();
}


void LIB_TREE_MODEL_ADAPTER::createMissingColumns()
{
    for( const wxString& colName : m_shownColumns )
    {
        if( !m_colNameMap.count( colName ) )
            doAddColumn( colName, colName == wxT( "Description" ) );
    }
}


void LIB_TREE_MODEL_ADAPTER::resortTree()
{
    // See UpdateSearchString -- the resort tears down rows that any queued GtkTreeView
    // scroll target may still reference (#24433).
    KIPLATFORM::UI::CancelPendingScroll( m_widget );

    Freeze();
    BeforeReset();

    m_tree.SortNodes( m_sort_mode == BEST_MATCH );

    AfterReset();
    Thaw();
}


wxDataViewColumn* LIB_TREE_MODEL_ADAPTER::doAddColumn( const wxString& aHeader, bool aTranslate )
{
    wxString translatedHeader = aTranslate ? wxGetTranslation( aHeader ) : aHeader;

    // The extent of the text doesn't take into account the space on either side
    // in the header, so artificially pad it
    wxSize headerMinWidth = KIUI::GetTextSize( translatedHeader + wxT( "MMM" ), m_widget );

    if( !m_colWidths.count( aHeader ) || m_colWidths[aHeader] < headerMinWidth.x )
        m_colWidths[aHeader] = headerMinWidth.x;

    int index = (int) m_columns.size();

    LIB_TREE_RENDERER* renderer = new LIB_TREE_RENDERER();

    // A clipped state reads by its start, as "Pending R..."
    if( aHeader == _HKI( "Lifecycle" ) )
        renderer->EnableEllipsize( wxELLIPSIZE_END );

    wxDataViewColumn* col = new wxDataViewColumn( translatedHeader, renderer, index, m_colWidths[aHeader], wxALIGN_NOT,
                                                  wxDATAVIEW_CELL_INERT | (int) wxDATAVIEW_COL_RESIZABLE );
    m_widget->AppendColumn( col );

    col->SetMinWidth( headerMinWidth.x );

    m_columns.emplace_back( col );
    m_colNameMap[aHeader] = col;
    m_colIdxMap[m_columns.size() - 1] = aHeader;

    return col;
}


LIB_ID LIB_TREE_MODEL_ADAPTER::GetAliasFor( const wxDataViewItem& aSelection ) const
{
    const LIB_TREE_NODE* node = ToNode( aSelection );
    return node ? node->m_LibId : LIB_ID();
}


int LIB_TREE_MODEL_ADAPTER::GetUnitFor( const wxDataViewItem& aSelection ) const
{
    const LIB_TREE_NODE* node = ToNode( aSelection );
    return node ? node->m_Unit : 0;
}


LIB_TREE_NODE::TYPE LIB_TREE_MODEL_ADAPTER::GetTypeFor( const wxDataViewItem& aSelection ) const
{
    const LIB_TREE_NODE* node = ToNode( aSelection );
    return node ? node->m_Type : LIB_TREE_NODE::TYPE::INVALID;
}


LIB_TREE_NODE* LIB_TREE_MODEL_ADAPTER::GetTreeNodeFor( const wxDataViewItem& aSelection ) const
{
    return ToNode( aSelection );
}


wxDataViewItem LIB_TREE_MODEL_ADAPTER::FindItem( const LIB_ID& aLibId )
{
    return ToItem( findNode( aLibId ) );
}


wxDataViewItem LIB_TREE_MODEL_ADAPTER::GetCurrentDataViewItem()
{
    return FindItem( m_preselect_lib_id );
}


unsigned int LIB_TREE_MODEL_ADAPTER::GetChildren( const wxDataViewItem& aItem,
                                                  wxDataViewItemArray& aChildren ) const
{
    const LIB_TREE_NODE* node = ( aItem.IsOk() ? ToNode( aItem ) : &m_tree );
    unsigned int         count = 0;

    if( node->m_Type == LIB_TREE_NODE::TYPE::ROOT
            || node->m_Type == LIB_TREE_NODE::TYPE::LIBRARY
            || ( m_show_units && node->m_Type == LIB_TREE_NODE::TYPE::ITEM ) )
    {
        for( std::unique_ptr<LIB_TREE_NODE> const& child: node->m_Children )
        {
            if( child->m_Score > 0 )
            {
                aChildren.Add( ToItem( &*child ) );
                ++count;
            }
        }
    }

    return count;
}


void LIB_TREE_MODEL_ADAPTER::FinishTreeInitialization()
{
    wxDataViewColumn* col        = nullptr;
    size_t            idx        = 0;
    int               totalWidth = 0;
    wxString          header;

    for( ; idx < m_columns.size() - 1; idx++ )
    {
        KI_CHECK2( m_colIdxMap.count( idx ), continue );

        col    = m_columns[idx];
        header = m_colIdxMap[idx];

        KI_CHECK2( m_colWidths.count( header ), continue );

        col->SetWidth( m_colWidths[header] );
        totalWidth += col->GetWidth();
    }

    int remainingWidth = m_widget->GetSize().x - totalWidth;
    header = m_colIdxMap[idx];

    m_columns[idx]->SetWidth( std::max( m_colWidths[header], remainingWidth ) );
}


void LIB_TREE_MODEL_ADAPTER::RefreshTree()
{
    // Yes, this is an enormous hack.  But it works on all platforms, it doesn't suffer
    // the On^2 sorting issues that ItemChanged() does on OSX, and it doesn't lose the
    // user's scroll position (which re-attaching or deleting/re-inserting columns does).
    static int walk = 1;

    KI_CHECK( !m_columns.empty(), /* void */ );

    // Only use the widths read back if they are non-zero.
    // GTK returns the displayed width of the column, which is not calculated immediately
    if( m_columns[0]->GetWidth() > 0 )
    {
        for( const auto& [ colName, colPtr ] : m_colNameMap )
        {
            if( !colPtr )
                continue;

            int width = KIPLATFORM::UI::GetColumnWidth( colPtr ) - redrawNudge( colName );

            // Keep the prior sane width if a DPI change handed back a corrupt one.
            if( IsValidColumnWidth( width ) )
                m_colWidths[ colName ] = width;
        }
    }

    // The nudge only forces the redraw; the widths read back and saved leave it out
    auto first = m_colWidths.begin();
    auto second = std::next( first );

    m_redrawNudge.clear();

    for( const auto& [ colName, colPtr ] : m_colNameMap )
    {
        if( colPtr == m_columns[0] || colPtr == nullptr )
            continue;

        KI_CHECK2( m_colWidths.count( colName ), continue );

        if( colName == first->first )
            m_redrawNudge[colName] = walk;
        else if( second != m_colWidths.end() && colName == second->first )
            m_redrawNudge[colName] = -walk;

        colPtr->SetWidth( m_colWidths[ colName ] + redrawNudge( colName ) );
    }

    walk = -walk;
}


int LIB_TREE_MODEL_ADAPTER::redrawNudge( const wxString& aColumn ) const
{
    auto it = m_redrawNudge.find( aColumn );
    return it == m_redrawNudge.end() ? 0 : it->second;
}


bool LIB_TREE_MODEL_ADAPTER::HasContainerColumns( const wxDataViewItem& aItem ) const
{
    return IsContainer( aItem );
}


bool LIB_TREE_MODEL_ADAPTER::IsContainer( const wxDataViewItem& aItem ) const
{
    LIB_TREE_NODE* node = ToNode( aItem );
    return node ? node->m_Children.size() : true;
}


wxDataViewItem LIB_TREE_MODEL_ADAPTER::GetParent( const wxDataViewItem& aItem ) const
{
    if( m_freeze )
        return ToItem( nullptr );

    LIB_TREE_NODE* node   = ToNode( aItem );

    if( !node || node->m_Type == LIB_TREE_NODE::TYPE::INVALID )
        return ToItem( nullptr );

    LIB_TREE_NODE* parent = node->m_Parent;

    // wxDataViewModel has no root node, but rather top-level elements have an invalid (null) parent.
    if( !parent || parent->m_Type == LIB_TREE_NODE::TYPE::ROOT )
        return ToItem( nullptr );

    return ToItem( parent );
}


void LIB_TREE_MODEL_ADAPTER::GetValue( wxVariant& aVariant, const wxDataViewItem& aItem,
                                       unsigned int aCol ) const
{
    if( IsFrozen() )
    {
        aVariant = wxEmptyString;
        return;
    }

    LIB_TREE_NODE* node = ToNode( aItem );
    KI_CHECK( node, /* void */ );

    aVariant = nodeText( node, aCol );
}


bool LIB_TREE_MODEL_ADAPTER::GetAttr( const wxDataViewItem& aItem, unsigned int aCol,
                                      wxDataViewItemAttr& aAttr ) const
{
    if( IsFrozen() )
        return false;

    LIB_TREE_NODE* node = ToNode( aItem );
    KI_CHECK( node, false );

    if( node->m_Unavailable )
    {
        aAttr.SetColour( wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );
        return true;
    }

    if( node->m_Type == LIB_TREE_NODE::TYPE::ITEM )
    {
        if( !node->m_IsRoot && aCol == 0 )
        {
            // Names of non-root aliases are italicized
            aAttr.SetItalic( true );
            return true;
        }
    }

    return false;
}


void LIB_TREE_MODEL_ADAPTER::expandAncestors( const LIB_TREE_NODE* aNode )
{
    m_widget->ExpandAncestors( ToItem( aNode ) );
}


void LIB_TREE_MODEL_ADAPTER::ensureVisible( const LIB_TREE_NODE* aNode )
{
    EnsureVisibleIfEnabled( m_widget, ToItem( aNode ) );
}


void LIB_TREE_MODEL_ADAPTER::RefillGroup( LIB_TREE_NODE_LIBRARY&                               aGroup,
                                          const std::function<void( LIB_TREE_NODE_LIBRARY& )>& aFill )
{
    KI_CHECK( aGroup.m_IsExternalResultsGroup, /* void */ );

    // The selection may be a row about to be deleted; see UpdateSearchString
    m_widget->UnselectAll();

    ResetTreeView reset( *this );

    aGroup.m_Children.clear();
    aFill( aGroup );
    aGroup.AssignIntrinsicRanks( m_shownColumns );
    aGroup.UpdateScore( {}, m_filter );
    aGroup.SortNodes( m_sort_mode == BEST_MATCH );
}

void LIB_TREE_MODEL_ADAPTER::FitOfferedColumn()
{
    // Only a tree on screen has the width its pane gives it
    if( !m_widget || !m_widget->IsShownOnScreen() )
        return;

    if( m_fitOffered )
    {
        const auto [header, after] = *std::exchange( m_fitOffered, std::nullopt );
        m_autoFit = AUTO_FIT{ header, after, 0, 0, mayNarrow( header, after ) };
        m_cellsChanged = false;
    }
    else if( !m_autoFit || !std::exchange( m_cellsChanged, false ) )
    {
        return;
    }

    auto before = m_colNameMap.find( m_autoFit->after );
    auto offered = m_colNameMap.find( m_autoFit->header );

    if( before == m_colNameMap.end() || offered == m_colNameMap.end() || !before->second || !offered->second )
    {
        m_autoFit.reset();
        return;
    }

    wxDataViewColumn* beforeCol = before->second;
    wxDataViewColumn* offeredCol = offered->second;

    auto shownWidth = [&]( const wxString& aHeader, const wxDataViewColumn* aColumn )
    {
        return KIPLATFORM::UI::GetColumnWidth( aColumn ) - redrawNudge( aHeader );
    };

    if( m_autoFit->width != 0
        && ( shownWidth( m_autoFit->header, offeredCol ) != m_autoFit->width
             || shownWidth( m_autoFit->after, beforeCol ) != m_autoFit->afterWidth ) )
    {
        // The fit follows states as they land until the user sizes either column
        m_autoFit.reset();
        return;
    }

    // Recently Used and Already Placed can bring in a scrollbar after the fit, which must not clip the column
    const int           scrollbar = wxSystemSettings::GetMetric( wxSYS_VSCROLL_X, m_widget );
    const int           shownAfter = shownWidth( m_autoFit->after, beforeCol );
    const FITTED_WIDTHS fitted = FitWidths( m_widget->GetClientSize().x, scrollbar, widestCell( m_autoFit->header ),
                                            offeredCol->GetMinWidth(), shownAfter, beforeCol->GetMinWidth(),
                                            m_autoFit->narrowAfter );

    m_colWidths[m_autoFit->header] = fitted.offered;
    m_cfg.auto_widths[m_autoFit->header] = fitted.offered;
    offeredCol->SetWidth( fitted.offered + redrawNudge( m_autoFit->header ) );

    if( m_autoFit->narrowAfter )
    {
        if( fitted.after != shownAfter )
        {
            m_colWidths[m_autoFit->after] = fitted.after;
            beforeCol->SetWidth( fitted.after + redrawNudge( m_autoFit->after ) );
        }

        // Once saved, a default width the fit left alone would otherwise read as the user's
        m_cfg.auto_widths[m_autoFit->after] = fitted.after;
    }

    m_autoFit->width = fitted.offered;
    m_autoFit->afterWidth = fitted.after;
}

int LIB_TREE_MODEL_ADAPTER::cellWidth( const wxString& aText ) const
{
    // Errs wide of any platform's cell padding, so an ellipsized state always gets its tooltip
    return KIUI::GetTextSize( aText, m_widget ).x + m_widget->FromDIP( 16 );
}

int LIB_TREE_MODEL_ADAPTER::widestCell( const wxString& aHeader ) const
{
    // Cells repeat a handful of states, so each distinct text is measured once
    std::set<wxString> texts;

    for( const std::unique_ptr<LIB_TREE_NODE>& lib : m_tree.m_Children )
    {
        for( const std::unique_ptr<LIB_TREE_NODE>& node : lib->m_Children )
            texts.insert( fieldText( *node, aHeader ) );
    }

    int widest = 0;

    for( const wxString& text : texts )
    {
        if( !text.IsEmpty() )
            widest = std::max( widest, cellWidth( cellText( text ) ) );
    }

    return widest;
}

void LIB_TREE_MODEL_ADAPTER::FollowLifecycle()
{
    if( m_lifecycleListener || !libraryType() || !MDW_LIBRARY_SOURCES::TeamLibrariesEnabled() )
        return;

    m_lifecycleListener = MDW_MEMBER_INDEX::Get().Listen(
            [this]( const MDW_MEMBER_CHANGES& aChanges )
            {
                RefreshLifecycle( aChanges );

                if( m_widget )
                {
                    createMissingColumns();
                    m_widget->Refresh();
                }
            } );
}

wxString LIB_TREE_MODEL_ADAPTER::ClippedLifecycle( const wxDataViewItem& aItem, const wxDataViewColumn* aColumn ) const
{
    const wxString       lifecycle = _HKI( "Lifecycle" );
    const LIB_TREE_NODE* node = aItem.IsOk() ? ToNode( aItem ) : nullptr;
    auto                 column = m_colNameMap.find( lifecycle );

    if( !node || !m_widget || column == m_colNameMap.end() || !aColumn || column->second != aColumn )
        return wxEmptyString;

    auto field = node->m_Fields.find( lifecycle );

    if( field == node->m_Fields.end() || field->second.IsEmpty() )
        return wxEmptyString;

    wxString state = cellText( field->second );

    if( cellWidth( state ) <= aColumn->GetWidth() )
        return wxEmptyString;

    return state;
}

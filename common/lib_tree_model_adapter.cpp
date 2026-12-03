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
 * @file lib_tree_model_adapter.cpp
 * What LIB_TREE_MODEL_ADAPTER does without the GUI toolkit: the libraries and their items, the
 * columns, the search and the pinned libraries.  The model of the view is in
 * lib_tree_model_adapter_wx.cpp (and in qt/common/lib_tree_model_adapter_qt.cpp).
 */

#include <eda_base_frame.h>
#include <eda_pattern_match.h>
#include <kiface_base.h>
#include <kiplatform/ui.h>
#include <core/kicad_algo.h>
#include <libraries/library_manager.h>
#include <mdw/client/mdw_baseline_design.h>
#include <mdw/client/mdw_library.h>
#include <mdw/client/mdw_library_sources.h>
#include <mdw/client/mdw_source.h>
#include <pgm_base.h>
#include <string_utils.h>
#include <widgets/mdw_member_index.h>
#include <widgets/mdw_part_state.h>
#include <lib_tree_model_adapter.h>
#include <project/project_file.h>
#include <settings/app_settings.h>
#include <wx/tokenzr.h>
#include <wx/log.h>
#include <core/ki_assert.h>


bool LIB_TREE_MODEL_ADAPTER::IsValidColumnWidth( int aWidth )
{
    // An out-of-range persisted width (seen after mixed-DPI monitor changes) can push the
    // tree content out of view and leave the chooser unusable, so anything outside a width
    // that could legitimately fit on a display is treated as corrupt rather than a resize.
    return aWidth > 0 && aWidth <= MAX_COL_WIDTH;
}


LIB_TREE_MODEL_ADAPTER::LIB_TREE_MODEL_ADAPTER( EDA_BASE_FRAME* aParent, const wxString& aPinnedKey,
                                                APP_SETTINGS_BASE::LIB_TREE& aSettingsStruct ) :
        m_parent( aParent ),
        m_cfg( aSettingsStruct ),
        m_widget( nullptr ),
        m_lazyLoadHandler( nullptr ),
        m_sort_mode( BEST_MATCH ),
        m_show_units( true ),
        m_preselect_unit( 0 ),
        m_freeze( 0 ),
        m_filter( nullptr )
{
    // Default column widths.  Do not translate these names.
    m_colWidths[ _HKI( "Item" ) ] = 300;
    m_colWidths[ _HKI( "Description" ) ] = 600;

    m_availableColumns = { _HKI( "Item" ), _HKI( "Description" ) };

    loadColumnConfig();
}


LIB_TREE_MODEL_ADAPTER::~LIB_TREE_MODEL_ADAPTER()
{}


LIB_TREE_MODEL_ADAPTER::ResetTreeView::ResetTreeView( LIB_TREE_MODEL_ADAPTER& aAdapter ) :
        m_adapter( aAdapter )
{
    // A queued GtkTreeView scroll holds a row reference into the nodes the caller is about to
    // free, so drop it while those rows are still valid (#24433, #24757)
#ifndef KICAD_WX_FREE
    KIPLATFORM::UI::CancelPendingScroll( m_adapter.m_widget );
#endif

    m_adapter.Freeze();
    m_adapter.BeforeReset();
}


LIB_TREE_MODEL_ADAPTER::ResetTreeView::~ResetTreeView()
{
    // AfterReset rebuilds the view from GetParent(), which reports no parents while frozen
    m_adapter.Thaw();
    m_adapter.AfterReset();
}


TOOL_DISPATCHER* LIB_TREE_MODEL_ADAPTER::GetToolDispatcher() const
{
    return m_parent->GetToolDispatcher();
}


void LIB_TREE_MODEL_ADAPTER::loadColumnConfig()
{
    for( const std::pair<const wxString, int>& pair : m_cfg.column_widths )
    {
        if( IsValidColumnWidth( pair.second ) )
            m_colWidths[pair.first] = pair.second;
    }

    m_shownColumns = m_cfg.columns;

    if( m_shownColumns.empty() )
        m_shownColumns = {  _HKI( "Item" ), _HKI( "Description" ) };

    if( m_shownColumns[0] != _HKI( "Item" ) )
        m_shownColumns.insert( m_shownColumns.begin(), _HKI( "Item" ) );
}


void LIB_TREE_MODEL_ADAPTER::ShowUnits( bool aShow )
{
    m_show_units = aShow;
}


void LIB_TREE_MODEL_ADAPTER::SetPreselectNode( const LIB_ID& aLibId, int aUnit )
{
    m_preselect_lib_id = aLibId;
    m_preselect_unit = aUnit;
}


LIB_TREE_NODE_LIBRARY& LIB_TREE_MODEL_ADAPTER::DoAddLibraryNode( const wxString& aNodeName, const wxString& aDesc,
                                                                 bool pinned )
{
    LIB_TREE_NODE_LIBRARY& lib_node = m_tree.AddLib( aNodeName, aDesc );

    lib_node.m_Pinned = pinned;

    return lib_node;
}


LIB_TREE_NODE_LIBRARY& LIB_TREE_MODEL_ADAPTER::DoAddLibrary( const wxString& aNodeName, const wxString& aDesc,
                                                             const std::vector<LIB_TREE_ITEM*>& aItemList,
                                                             bool pinned, bool presorted )
{
    LIB_TREE_NODE_LIBRARY& lib_node = DoAddLibraryNode( aNodeName, aDesc, pinned );

    for( LIB_TREE_ITEM* item: aItemList )
    {
        if( item )
            lib_node.AddItem( item );
    }

    lib_node.AssignIntrinsicRanks( m_shownColumns, presorted );

    return lib_node;
}


void LIB_TREE_MODEL_ADAPTER::RemoveGroup( bool aRecentGroup, bool aPlacedGroup )
{
    m_tree.RemoveGroup( aRecentGroup, aPlacedGroup );
}


LIB_TREE_NODE* LIB_TREE_MODEL_ADAPTER::findNode( const LIB_ID& aLibId )
{
    for( std::unique_ptr<LIB_TREE_NODE>& lib: m_tree.m_Children )
    {
        if( lib->m_Name != aLibId.GetLibNickname().wx_str() )
            continue;

        // if part name is not specified, return the library node
        if( aLibId.GetLibItemName() == "" )
            return lib.get();

        for( std::unique_ptr<LIB_TREE_NODE>& alias: lib->m_Children )
        {
            if( alias->m_Name == aLibId.GetLibItemName().wx_str() )
                return alias.get();
        }

        break;  // could not find the part in the requested library
    }

    return nullptr;
}


wxString LIB_TREE_MODEL_ADAPTER::nodeText( const LIB_TREE_NODE* node, unsigned int aCol ) const
{
    wxString valueStr;

    switch( aCol )
    {
    case NAME_COL:
        if( node->m_Pinned )
            valueStr = GetPinningSymbol() + UnescapeString( node->m_Name );
        else
            valueStr = UnescapeString( node->m_Name );

        break;

    default:
        if( m_colIdxMap.count( aCol ) )
        {
            const wxString& key = m_colIdxMap.at( aCol );

            if( key == wxT( "Description" ) )
                valueStr = UnescapeString( node->m_Desc );
            else
                valueStr = UnescapeString( fieldText( *node, key ) );
        }

        break;
    }

    valueStr.Replace( wxS( "\n" ), wxS( " " ) ); // Clear line breaks

    return valueStr;
}


void LIB_TREE_MODEL_ADAPTER::scoreAndSortNodes( const wxString& aSearch )
{
    // Don't cause KiCad to hang if someone accidentally pastes the PCB or schematic into
    // the search box.
    constexpr int MAX_TERMS = 100;

    wxString search( aSearch );

    if( search.StartsWith( "::" ) )
        search = search.Mid( 2 );

    wxStringTokenizer                                  tokenizer( search, " \t\r\n", wxTOKEN_STRTOK );
    std::vector<std::unique_ptr<EDA_COMBINED_MATCHER>> termMatchers;

    while( tokenizer.HasMoreTokens() && termMatchers.size() < MAX_TERMS )
    {
        wxString term = tokenizer.GetNextToken().Lower();
        termMatchers.emplace_back( std::make_unique<EDA_COMBINED_MATCHER>( term, CTX_LIBITEM ) );
    }

    m_tree.UpdateScore( termMatchers, m_filter );

    m_tree.SortNodes( m_sort_mode == BEST_MATCH );
}


void LIB_TREE_MODEL_ADAPTER::PinLibrary( LIB_TREE_NODE* aTreeNode )
{
    m_parent->Prj().PinLibrary( aTreeNode->m_LibId.GetLibNickname(), getLibType() );
    aTreeNode->m_Pinned = true;

    resortTree();
    ensureVisible( aTreeNode );
}


void LIB_TREE_MODEL_ADAPTER::UnpinLibrary( LIB_TREE_NODE* aTreeNode )
{
    m_parent->Prj().UnpinLibrary( aTreeNode->m_LibId.GetLibNickname(), getLibType() );
    aTreeNode->m_Pinned = false;

    resortTree();
    // Keep focus at top when unpinning
}


void LIB_TREE_MODEL_ADAPTER::ShowChangedLanguage()
{
    recreateColumns();

    for( const std::unique_ptr<LIB_TREE_NODE>& lib: m_tree.m_Children )
    {
        if( lib->m_IsRecentlyUsedGroup )
            lib->m_Name = wxT( "-- " ) + _( "Recently Used" ) + wxT( " --" );
        else if( lib->m_IsAlreadyPlacedGroup )
            lib->m_Name = wxT( "-- " ) + _( "Already Placed" ) + wxT( " --" );
    }
}


void LIB_TREE_MODEL_ADAPTER::addColumnIfNecessary( const wxString& aHeader )
{
    // A column shown from the settings is created before its data is offered, yet must stay pickable once hidden
    if( !alg::contains( m_availableColumns, aHeader ) )
        m_availableColumns.emplace_back( aHeader );

    // Columns will be created later
    if( !m_colNameMap.count( aHeader ) )
        m_colNameMap[aHeader] = nullptr;
}


void LIB_TREE_MODEL_ADAPTER::SetShownColumns( const std::vector<wxString>& aColumnNames )
{
    bool recreate = m_shownColumns != aColumnNames;

    m_shownColumns = aColumnNames;

    if( recreate && m_widget )
        recreateColumns();

    for( std::unique_ptr<LIB_TREE_NODE>& lib: m_tree.m_Children )
        lib->AssignIntrinsicRanks( m_shownColumns );
}


int LIB_TREE_MODEL_ADAPTER::GetItemCount() const
{
    int n = 0;

    for( const std::unique_ptr<LIB_TREE_NODE>& lib: m_tree.m_Children )
    {
        if( lib->m_IsExternalResultsGroup )
            continue;

        if( m_filter )
        {
            for( const std::unique_ptr<LIB_TREE_NODE>& child : lib->m_Children )
            {
                if( (*m_filter)( *child ) )
                    n++;
            }
        }
        else
        {
            n += lib->m_Children.size();
        }
    }

    return n;
}


void recursiveDescent( LIB_TREE_NODE& aNode, const std::function<int( const LIB_TREE_NODE* )>& f )
{
    for( std::unique_ptr<LIB_TREE_NODE>& node: aNode.m_Children )
    {
        int r = f( node.get() );

        if( r == 0 )
            break;
        else if( r == -1 )
            continue;

        recursiveDescent( *node, f );
    }
}


const LIB_TREE_NODE* LIB_TREE_MODEL_ADAPTER::showResults()
{
    const LIB_TREE_NODE* firstMatch = nullptr;

    // Expand parents of leaf nodes with some level of matching
    recursiveDescent( m_tree,
            [&]( const LIB_TREE_NODE* n )
            {
                if( n->m_Type == LIB_TREE_NODE::TYPE::ITEM && n->m_Score > 1 )
                {
                    // Mirror the sort order (see LIB_TREE_NODE::Compare): an exact match
                    // outranks any score, otherwise the higher score wins.  Otherwise the
                    // view would scroll to a high-scoring item that isn't at the top.
                    if( !firstMatch )
                        firstMatch = n;
                    else if( n->m_ExactMatch && !firstMatch->m_ExactMatch )
                        firstMatch = n;
                    else if( n->m_ExactMatch == firstMatch->m_ExactMatch && n->m_Score > firstMatch->m_Score )
                        firstMatch = n;

                    expandAncestors( n );
                }

                return 1; // keep going to expand ancestors of all found items
            } );

    // If no matches, find and show the preselect node
    if( !firstMatch && m_preselect_lib_id.IsValid() )
    {
        recursiveDescent( m_tree,
                [&]( const LIB_TREE_NODE* n )
                {
                    // Don't match the recent and already placed libraries
                    if( n->m_Name.StartsWith( "-- " ) )
                        return -1; // Skip this node and its children

                    // A row the filter hides has no native row to select
                    if( n->m_Score <= 0 )
                        return -1;

                    if( n->m_Type == LIB_TREE_NODE::TYPE::ITEM
                              && ( n->m_Children.empty() || !m_preselect_unit )
                              && m_preselect_lib_id == n->m_LibId )
                    {
                        firstMatch = n;
                        expandAncestors( n );
                        return 0;
                    }
                    else if( n->m_Type == LIB_TREE_NODE::TYPE::UNIT
                              && ( m_preselect_unit && m_preselect_unit == n->m_Unit )
                              && m_preselect_lib_id == n->m_Parent->m_LibId )
                    {
                        firstMatch = n;
                        expandAncestors( n );
                        return 0;
                    }

                    return 1;
                } );
    }

    // If still no matches expand a single library if there is only one
    if( !firstMatch )
    {
        int libraries = 0;

        for( const std::unique_ptr<LIB_TREE_NODE>& child : m_tree.m_Children )
        {
            if( !child->m_Name.StartsWith( "-- " ) )
                 libraries++;
        }

        if( libraries != 1 )
            return nullptr;

        recursiveDescent( m_tree,
                [&]( const LIB_TREE_NODE* n )
                {
                    if( n->m_Score <= 0 )
                        return -1;

                    if( n->m_Type == LIB_TREE_NODE::TYPE::ITEM )
                    {
                        firstMatch = n;
                        expandAncestors( n );
                        return 0;
                    }

                    return 1;
                } );
    }

    return firstMatch;
}


void LIB_TREE_MODEL_ADAPTER::offerColumn( const wxString& aHeader, const wxString& aAfter )
{
    if( !alg::contains( m_cfg.offered_columns, aHeader ) )
    {
        m_cfg.offered_columns.push_back( aHeader );

        if( !alg::contains( m_shownColumns, aHeader ) )
        {
            std::vector<wxString> shown = m_shownColumns;
            auto                  after = std::find( shown.begin(), shown.end(), aAfter );

            // Appended last, a new column starts off-screen in a narrow tree pane
            shown.insert( after == shown.end() ? shown.end() : after + 1, aHeader );
            SetShownColumns( shown );
        }
    }

    auto after = std::find( m_shownColumns.begin(), m_shownColumns.end(), aAfter );

    // Each tree fits again while the saved width is still the last fit's, so only a width the user set sticks
    if( !m_armedFits.contains( aHeader ) && isAutoWidth( aHeader ) && after != m_shownColumns.end()
        && after + 1 != m_shownColumns.end() && *( after + 1 ) == aHeader )
    {
        m_armedFits.insert( aHeader );
        m_fitOffered = std::make_pair( aHeader, aAfter );
    }
}

bool LIB_TREE_MODEL_ADAPTER::isAutoWidth( const wxString& aHeader ) const
{
    auto saved = m_cfg.column_widths.find( aHeader );

    if( saved == m_cfg.column_widths.end() )
        return true;

    if( auto fitted = m_cfg.auto_widths.find( aHeader ); fitted != m_cfg.auto_widths.end() )
        return saved->second == fitted->second;

    // Builds before the record fitted Lifecycle without keeping it, where any other saved width is the user's
    return aHeader == _HKI( "Lifecycle" );
}

bool LIB_TREE_MODEL_ADAPTER::mayNarrow( const wxString& aHeader, const wxString& aAfter ) const
{
    // A column offered for the first time ever would start out of sight behind any saved width
    return isAutoWidth( aAfter )
           || ( !m_cfg.column_widths.contains( aHeader ) && !m_cfg.auto_widths.contains( aHeader ) );
}

LIB_TREE_MODEL_ADAPTER::FITTED_WIDTHS LIB_TREE_MODEL_ADAPTER::FitWidths( int aClient, int aScrollbar, int aWidest,
                                                                         int aOfferedMin, int aAfter, int aAfterMin,
                                                                         bool aNarrowAfter )
{
    const int room = aClient - aScrollbar;

    // A long state may take more than half the pane, but names stay readable in the third left to them
    const int     keep = std::max( aAfterMin, room / 3 );
    FITTED_WIDTHS fitted;

    fitted.offered = std::max( aOfferedMin, std::min( aWidest, room - keep ) );
    fitted.after = aAfter;

    // A default Item column alone fills a narrow pane, which pushes the column after it out of sight
    if( aNarrowAfter && room - fitted.offered < aAfter )
        fitted.after = std::max( aAfterMin, room - fitted.offered );

    return fitted;
}

wxString LIB_TREE_MODEL_ADAPTER::cellText( const wxString& aField )
{
    // As GetValue draws it
    wxString text = UnescapeString( aField );
    text.Replace( wxS( "\n" ), wxS( " " ) );
    return text;
}

void LIB_TREE_MODEL_ADAPTER::RefreshLifecycle()
{
    for( std::unique_ptr<LIB_TREE_NODE>& lib : m_tree.m_Children )
        RefreshLifecycle( static_cast<LIB_TREE_NODE_LIBRARY&>( *lib ) );
}

void LIB_TREE_MODEL_ADAPTER::RefreshLifecycle( LIB_TREE_NODE_LIBRARY& aLibNode )
{
    std::optional<MDW_LIBRARY_TYPE> type = libraryType();

    if( !type )
        return;

    const LIBRARY_TABLE_TYPE tableType =
            *type == MDW_LIBRARY_TYPE::SYMBOL ? LIBRARY_TABLE_TYPE::SYMBOL : LIBRARY_TABLE_TYPE::FOOTPRINT;

    if( std::optional<LIBRARY_TABLE_ROW*> row = Pgm().GetLibraryManager().GetRow( tableType, aLibNode.m_Name ) )
        showLifecycle( aLibNode, *type, **row );

    showInGroups( aLibNode );
}

void LIB_TREE_MODEL_ADAPTER::RefreshLifecycle( const MDW_MEMBER_CHANGES& aChanges )
{
    std::set<std::pair<wxString, wxString>> bound;
    std::set<wxString>                      boundLocators;

    for( const auto& [name, team] : m_teamLibs )
    {
        bound.insert( team );
        boundLocators.insert( team.first );
    }

    auto unbound = [&]( const std::pair<wxString, wxString>& aLib )
    {
        return aLib.second.IsEmpty() ? !boundLocators.contains( aLib.first ) : !bound.contains( aLib );
    };

    // A plain row binds only when its source connects, which notifies all, or to a library another tree listed
    // Walking every plain row on each listing would make a refetch quadratic
    const bool mayBind = aChanges.all || std::ranges::any_of( aChanges.libraries, unbound );

    for( std::unique_ptr<LIB_TREE_NODE>& lib : m_tree.m_Children )
    {
        auto team = m_teamLibs.find( lib->m_Name );

        if( team == m_teamLibs.end() ? mayBind : aChanges.Has( team->second.first, team->second.second ) )
            RefreshLifecycle( static_cast<LIB_TREE_NODE_LIBRARY&>( *lib ) );
    }
}

std::optional<MDW_LIBRARY_TYPE> LIB_TREE_MODEL_ADAPTER::libraryType()
{
    switch( getLibType() )
    {
    case PROJECT::LIB_TYPE_T::SYMBOL_LIB:    return MDW_LIBRARY_TYPE::SYMBOL;
    case PROJECT::LIB_TYPE_T::FOOTPRINT_LIB: return MDW_LIBRARY_TYPE::FOOTPRINT;
    default:                                 return std::nullopt;
    }
}

void LIB_TREE_MODEL_ADAPTER::showInGroups( const LIB_TREE_NODE_LIBRARY& aLibNode )
{
    const wxString lifecycle = _HKI( "Lifecycle" );

    for( std::unique_ptr<LIB_TREE_NODE>& group : m_tree.m_Children )
    {
        if( !group->m_IsRecentlyUsedGroup && !group->m_IsAlreadyPlacedGroup )
            continue;

        for( std::unique_ptr<LIB_TREE_NODE>& node : group->m_Children )
        {
            if( node->m_LibId.GetUniStringLibNickname() != aLibNode.m_Name )
                continue;

            auto item = std::ranges::find_if( aLibNode.m_Children,
                                              [&]( const std::unique_ptr<LIB_TREE_NODE>& aItem )
                                              {
                                                  return aItem->m_LibId == node->m_LibId;
                                              } );
            const wxString* state = nullptr;

            if( item != aLibNode.m_Children.end() )
            {
                if( auto field = ( *item )->m_Fields.find( lifecycle ); field != ( *item )->m_Fields.end() )
                    state = &field->second;
            }

            setLifecycle( *node, state );
        }
    }
}

wxString LIB_TREE_MODEL_ADAPTER::lifecycleInfo( const LIB_ID& aLibId )
{
    std::optional<MDW_LIBRARY_TYPE> type = libraryType();

    if( !type )
        return wxEmptyString;

    std::optional<MDW_PART_FACTS> facts = MDW_MEMBER_INDEX::Get().LatestFacts( *type, aLibId );

    if( !facts )
        return wxEmptyString;

    return wxS( "<p><b>" ) + _( "Lifecycle" ) + wxS( ":</b> " ) + EscapeHTML( MdwPlacedStatusText( *facts ) )
           + wxS( "</p>" );
}

void LIB_TREE_MODEL_ADAPTER::UpdateItem( LIB_TREE_NODE_ITEM& aNode, LIB_TREE_ITEM* aItem )
{
    aNode.Update( aItem );

    // The item's own Lifecycle field just replaced its source's state
    if( LIB_TREE_NODE_LIBRARY* lib = dynamic_cast<LIB_TREE_NODE_LIBRARY*>( aNode.m_Parent ) )
        RefreshLifecycle( *lib );

    // The lifecycle pass rebuilds only parts whose state changed, and this one's text changed regardless
    aNode.RebuildSearchTerms( m_shownColumns );
}

void LIB_TREE_MODEL_ADAPTER::showLifecycle( LIB_TREE_NODE_LIBRARY& aLibNode, MDW_LIBRARY_TYPE aType,
                                            const LIBRARY_TABLE_ROW& aRow )
{
    std::optional<MDW_TEAM_LIBRARY> binding = MdwTeamLibrary( aType, aRow );

    if( binding )
        m_teamLibs[aLibNode.m_Name] = { binding->source->Info().locator, binding->library_id };
    else
        m_teamLibs.erase( aLibNode.m_Name );

    if( !binding || !binding->source->Has( MDW_CAPABILITY_GROUP::LIFECYCLE ) )
    {
        applyLifecycle( aLibNode, binding.has_value(), false, nullptr );
        return;
    }

    std::map<wxString, wxString> states;

    if( const std::map<wxString, MDW_MEMBER_ENTRY>* members = MDW_MEMBER_INDEX::Get().Members( *binding ) )
    {
        // Each call copies the source's capabilities
        const MDW_CAPABILITIES capabilities = binding->source->Capabilities();

        for( const auto& [name, entry] : *members )
        {
            states[name] = MDW_PART_STATE::TreeCell( MDW_MEMBER_INDEX::StateName( capabilities, entry.member.state ),
                                                     entry.lock, false );
        }

        applyLifecycle( aLibNode, true, true, &states );
    }
    else
    {
        applyLifecycle( aLibNode, true, true, nullptr );
    }
}

void LIB_TREE_MODEL_ADAPTER::applyLifecycle( LIB_TREE_NODE_LIBRARY& aLibNode, bool aTeamRow, bool aHasLifecycle,
                                             const std::map<wxString, wxString>* aStates )
{
    const wxString lifecycle = _HKI( "Lifecycle" );

    bool wasManaged = m_lifecycleLibs.erase( aLibNode.m_Name );

    // An unmanaged library's own Lifecycle field is user data
    if( !aTeamRow && !wasManaged )
        return;

    if( aTeamRow && aHasLifecycle )
    {
        m_lifecycleLibs.insert( aLibNode.m_Name );

        // Released and revising parts otherwise look the same until opened
        addColumnIfNecessary( lifecycle );
        offerColumn( lifecycle, wxT( "Item" ) );
    }

    // Only the source's state counts, so drop any state shown while managed or written into a part's file
    for( std::unique_ptr<LIB_TREE_NODE>& node : aLibNode.m_Children )
    {
        const wxString* state = nullptr;

        if( aTeamRow && aHasLifecycle && aStates )
        {
            if( auto it = aStates->find( node->m_LibId.GetUniStringLibItemName() ); it != aStates->end() )
                state = &it->second;
        }

        setLifecycle( *node, state );
    }
}

void LIB_TREE_MODEL_ADAPTER::setLifecycle( LIB_TREE_NODE& aNode, const wxString* aState )
{
    const wxString lifecycle = _HKI( "Lifecycle" );

    auto field = aNode.m_Fields.find( lifecycle );
    bool shown = field != aNode.m_Fields.end();

    // A refresh mostly finds every state as it was, and rebuilding search terms is its main cost
    if( aState ? shown && field->second == *aState : !shown )
        return;

    if( aState )
        aNode.m_Fields[lifecycle] = *aState;
    else
        aNode.m_Fields.erase( field );

    // Searching matches the shown fields, so it follows the states
    aNode.RebuildSearchTerms( m_shownColumns );
    m_cellsChanged = true;
}

wxString LIB_TREE_MODEL_ADAPTER::fieldText( const LIB_TREE_NODE& aNode, const wxString& aKey ) const
{
    auto field = aNode.m_Fields.find( aKey );

    if( field == aNode.m_Fields.end() )
        return wxEmptyString;

    // Edits change with every keystroke, so they join a team part's state only as it is drawn
    if( aKey == _HKI( "Lifecycle" ) && aNode.m_Parent && m_lifecycleLibs.contains( aNode.m_Parent->m_Name )
        && isModified( aNode ) )
    {
        return MDW_PART_STATE::TreeCell( field->second, MDW_LOCK_INFO(), true );
    }

    return field->second;
}

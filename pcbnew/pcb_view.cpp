/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013-2023 CERN
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */


#include <algorithm>
#include <functional>
#include <iterator>
using namespace std::placeholders;

#include <pcb_view.h>
#include <pcb_display_options.h>
#include <gal/graphics_abstraction_layer.h>
#include <pcb_painter.h>
#include <footprint.h>
#include <board.h>
#include <pcb_board_outline.h>
#include <gal/graphics_abstraction_layer.h>
#include <settings/color_settings.h>
#include <core/ki_assert.h>
#include <ratsnest/ratsnest_view_item.h>

static const int GAL_LAYER_ORDER[] = {
    LAYER_UI_START + 9, LAYER_UI_START + 8, LAYER_UI_START + 7, LAYER_UI_START + 6, LAYER_UI_START + 5,
    LAYER_UI_START + 4, LAYER_UI_START + 3, LAYER_UI_START + 2, LAYER_UI_START + 1, LAYER_UI_START,

    LAYER_GP_OVERLAY, LAYER_ROUTER_PREVIEW_COLLISION, LAYER_SELECT_OVERLAY, LAYER_CONFLICTS_SHADOW,

    LAYER_DRC_HIGHLIGHTED, LAYER_DRC_ERROR, LAYER_DRC_WARNING, LAYER_DRC_EXCLUSION, LAYER_MARKER_SHADOWS,

    LAYER_PAD_NETNAMES, LAYER_VIA_NETNAMES,

    Dwgs_User, ZONE_LAYER_FOR( Dwgs_User ),
    POINT_LAYER_FOR( Dwgs_User ), Cmts_User, ZONE_LAYER_FOR( Cmts_User ), POINT_LAYER_FOR( Cmts_User ), Eco1_User,
    ZONE_LAYER_FOR( Eco1_User ), POINT_LAYER_FOR( Eco1_User ), Eco2_User, ZONE_LAYER_FOR( Eco2_User ),
    POINT_LAYER_FOR( Eco2_User ), Edge_Cuts, ZONE_LAYER_FOR( Edge_Cuts ), POINT_LAYER_FOR( Edge_Cuts ), Margin,
    ZONE_LAYER_FOR( Margin ), POINT_LAYER_FOR( Margin ),

    User_1, ZONE_LAYER_FOR( User_1 ), POINT_LAYER_FOR( User_1 ), User_2, ZONE_LAYER_FOR( User_2 ),
    POINT_LAYER_FOR( User_2 ), User_3, ZONE_LAYER_FOR( User_3 ), POINT_LAYER_FOR( User_3 ), User_4,
    ZONE_LAYER_FOR( User_4 ), POINT_LAYER_FOR( User_4 ), User_5, ZONE_LAYER_FOR( User_5 ), POINT_LAYER_FOR( User_5 ),
    User_6, ZONE_LAYER_FOR( User_6 ), POINT_LAYER_FOR( User_6 ), User_7, ZONE_LAYER_FOR( User_7 ),
    POINT_LAYER_FOR( User_7 ), User_8, ZONE_LAYER_FOR( User_8 ), POINT_LAYER_FOR( User_8 ), User_9,
    ZONE_LAYER_FOR( User_9 ), POINT_LAYER_FOR( User_9 ), User_10, ZONE_LAYER_FOR( User_10 ), POINT_LAYER_FOR( User_10 ),
    User_11, ZONE_LAYER_FOR( User_11 ), POINT_LAYER_FOR( User_11 ), User_12, ZONE_LAYER_FOR( User_12 ),
    POINT_LAYER_FOR( User_12 ), User_13, ZONE_LAYER_FOR( User_13 ), POINT_LAYER_FOR( User_13 ), User_14,
    ZONE_LAYER_FOR( User_14 ), POINT_LAYER_FOR( User_14 ), User_15, ZONE_LAYER_FOR( User_15 ),
    POINT_LAYER_FOR( User_15 ), User_16, ZONE_LAYER_FOR( User_16 ), POINT_LAYER_FOR( User_16 ), User_17,
    ZONE_LAYER_FOR( User_17 ), POINT_LAYER_FOR( User_17 ), User_18, ZONE_LAYER_FOR( User_18 ),
    POINT_LAYER_FOR( User_18 ), User_19, ZONE_LAYER_FOR( User_19 ), POINT_LAYER_FOR( User_19 ), User_20,
    ZONE_LAYER_FOR( User_20 ), POINT_LAYER_FOR( User_20 ), User_21, ZONE_LAYER_FOR( User_21 ),
    POINT_LAYER_FOR( User_21 ), User_22, ZONE_LAYER_FOR( User_22 ), POINT_LAYER_FOR( User_22 ), User_23,
    ZONE_LAYER_FOR( User_23 ), POINT_LAYER_FOR( User_23 ), User_24, ZONE_LAYER_FOR( User_24 ),
    POINT_LAYER_FOR( User_24 ), User_25, ZONE_LAYER_FOR( User_25 ), POINT_LAYER_FOR( User_25 ), User_26,
    ZONE_LAYER_FOR( User_26 ), POINT_LAYER_FOR( User_26 ), User_27, ZONE_LAYER_FOR( User_27 ),
    POINT_LAYER_FOR( User_27 ), User_28, ZONE_LAYER_FOR( User_28 ), POINT_LAYER_FOR( User_28 ), User_29,
    ZONE_LAYER_FOR( User_29 ), POINT_LAYER_FOR( User_29 ), User_30, ZONE_LAYER_FOR( User_30 ),
    POINT_LAYER_FOR( User_30 ), User_31, ZONE_LAYER_FOR( User_31 ), POINT_LAYER_FOR( User_31 ), User_32,
    ZONE_LAYER_FOR( User_32 ), POINT_LAYER_FOR( User_32 ), User_33, ZONE_LAYER_FOR( User_33 ),
    POINT_LAYER_FOR( User_33 ), User_34, ZONE_LAYER_FOR( User_34 ), POINT_LAYER_FOR( User_34 ), User_35,
    ZONE_LAYER_FOR( User_35 ), POINT_LAYER_FOR( User_35 ), User_36, ZONE_LAYER_FOR( User_36 ),
    POINT_LAYER_FOR( User_36 ), User_37, ZONE_LAYER_FOR( User_37 ), POINT_LAYER_FOR( User_37 ), User_38,
    ZONE_LAYER_FOR( User_38 ), POINT_LAYER_FOR( User_38 ), User_39, ZONE_LAYER_FOR( User_39 ),
    POINT_LAYER_FOR( User_39 ), User_40, ZONE_LAYER_FOR( User_40 ), POINT_LAYER_FOR( User_40 ), User_41,
    ZONE_LAYER_FOR( User_41 ), POINT_LAYER_FOR( User_41 ), User_42, ZONE_LAYER_FOR( User_42 ),
    POINT_LAYER_FOR( User_42 ), User_43, ZONE_LAYER_FOR( User_43 ), POINT_LAYER_FOR( User_43 ), User_44,
    ZONE_LAYER_FOR( User_44 ), POINT_LAYER_FOR( User_44 ), User_45, ZONE_LAYER_FOR( User_45 ),
    POINT_LAYER_FOR( User_45 ),

    POINT_LAYER_FOR( F_Cu ),

    LAYER_FP_TEXT, LAYER_FP_REFERENCES, LAYER_FP_VALUES,

    LAYER_SUBGRIDS,

    LAYER_RATSNEST, LAYER_ANCHOR, LAYER_POINTS, LAYER_VIA_STITCHING, LAYER_LOCKED_ITEM_SHADOW, LAYER_CONSTRAINT_SHADOW,
    LAYER_VIA_HOLES, LAYER_VIA_HOLEWALLS,
    LAYER_PAD_PLATEDHOLES, LAYER_PAD_HOLEWALLS, LAYER_NON_PLATEDHOLES, LAYER_VIA_THROUGH, LAYER_VIA_BLIND,
    LAYER_VIA_BURIED, LAYER_VIA_MICROVIA,

    LAYER_PAD_FR_NETNAMES, NETNAMES_LAYER_INDEX( F_Cu ), PAD_COPPER_LAYER_FOR( F_Cu ), VIA_COPPER_LAYER_FOR( F_Cu ),
    CLEARANCE_LAYER_FOR( F_Cu ),
    // POINT_LAYER_FOR( F_Cu ),
    F_Cu, ZONE_LAYER_FOR( F_Cu ), F_Mask, ZONE_LAYER_FOR( F_Mask ), F_SilkS, ZONE_LAYER_FOR( F_SilkS ), F_Paste,
    ZONE_LAYER_FOR( F_Paste ), F_Adhes, ZONE_LAYER_FOR( F_Adhes ), F_CrtYd, ZONE_LAYER_FOR( F_CrtYd ), F_Fab,
    ZONE_LAYER_FOR( F_Fab ),

    NETNAMES_LAYER_INDEX( In1_Cu ), PAD_COPPER_LAYER_FOR( In1_Cu ), VIA_COPPER_LAYER_FOR( In1_Cu ),
    CLEARANCE_LAYER_FOR( In1_Cu ), POINT_LAYER_FOR( In1_Cu ), In1_Cu, ZONE_LAYER_FOR( In1_Cu ),
    NETNAMES_LAYER_INDEX( In2_Cu ), PAD_COPPER_LAYER_FOR( In2_Cu ), VIA_COPPER_LAYER_FOR( In2_Cu ),
    CLEARANCE_LAYER_FOR( In2_Cu ), POINT_LAYER_FOR( In2_Cu ), In2_Cu, ZONE_LAYER_FOR( In2_Cu ),
    NETNAMES_LAYER_INDEX( In3_Cu ), PAD_COPPER_LAYER_FOR( In3_Cu ), VIA_COPPER_LAYER_FOR( In3_Cu ),
    CLEARANCE_LAYER_FOR( In3_Cu ), POINT_LAYER_FOR( In3_Cu ), In3_Cu, ZONE_LAYER_FOR( In3_Cu ),
    NETNAMES_LAYER_INDEX( In4_Cu ), PAD_COPPER_LAYER_FOR( In4_Cu ), VIA_COPPER_LAYER_FOR( In4_Cu ),
    CLEARANCE_LAYER_FOR( In4_Cu ), POINT_LAYER_FOR( In4_Cu ), In4_Cu, ZONE_LAYER_FOR( In4_Cu ),
    NETNAMES_LAYER_INDEX( In5_Cu ), PAD_COPPER_LAYER_FOR( In5_Cu ), VIA_COPPER_LAYER_FOR( In5_Cu ),
    CLEARANCE_LAYER_FOR( In5_Cu ), POINT_LAYER_FOR( In5_Cu ), In5_Cu, ZONE_LAYER_FOR( In5_Cu ),
    NETNAMES_LAYER_INDEX( In6_Cu ), PAD_COPPER_LAYER_FOR( In6_Cu ), VIA_COPPER_LAYER_FOR( In6_Cu ),
    CLEARANCE_LAYER_FOR( In6_Cu ), POINT_LAYER_FOR( In6_Cu ), In6_Cu, ZONE_LAYER_FOR( In6_Cu ),
    NETNAMES_LAYER_INDEX( In7_Cu ), PAD_COPPER_LAYER_FOR( In7_Cu ), VIA_COPPER_LAYER_FOR( In7_Cu ),
    CLEARANCE_LAYER_FOR( In7_Cu ), POINT_LAYER_FOR( In7_Cu ), In7_Cu, ZONE_LAYER_FOR( In7_Cu ),
    NETNAMES_LAYER_INDEX( In8_Cu ), PAD_COPPER_LAYER_FOR( In8_Cu ), VIA_COPPER_LAYER_FOR( In8_Cu ),
    CLEARANCE_LAYER_FOR( In8_Cu ), POINT_LAYER_FOR( In8_Cu ), In8_Cu, ZONE_LAYER_FOR( In8_Cu ),
    NETNAMES_LAYER_INDEX( In9_Cu ), PAD_COPPER_LAYER_FOR( In9_Cu ), VIA_COPPER_LAYER_FOR( In9_Cu ),
    CLEARANCE_LAYER_FOR( In9_Cu ), POINT_LAYER_FOR( In9_Cu ), In9_Cu, ZONE_LAYER_FOR( In9_Cu ),
    NETNAMES_LAYER_INDEX( In10_Cu ), PAD_COPPER_LAYER_FOR( In10_Cu ), VIA_COPPER_LAYER_FOR( In10_Cu ),
    CLEARANCE_LAYER_FOR( In10_Cu ), POINT_LAYER_FOR( In10_Cu ), In10_Cu, ZONE_LAYER_FOR( In10_Cu ),
    NETNAMES_LAYER_INDEX( In11_Cu ), PAD_COPPER_LAYER_FOR( In11_Cu ), VIA_COPPER_LAYER_FOR( In11_Cu ),
    CLEARANCE_LAYER_FOR( In11_Cu ), POINT_LAYER_FOR( In11_Cu ), In11_Cu, ZONE_LAYER_FOR( In11_Cu ),
    NETNAMES_LAYER_INDEX( In12_Cu ), PAD_COPPER_LAYER_FOR( In12_Cu ), VIA_COPPER_LAYER_FOR( In12_Cu ),
    CLEARANCE_LAYER_FOR( In12_Cu ), POINT_LAYER_FOR( In12_Cu ), In12_Cu, ZONE_LAYER_FOR( In12_Cu ),
    NETNAMES_LAYER_INDEX( In13_Cu ), PAD_COPPER_LAYER_FOR( In13_Cu ), VIA_COPPER_LAYER_FOR( In13_Cu ),
    CLEARANCE_LAYER_FOR( In13_Cu ), POINT_LAYER_FOR( In13_Cu ), In13_Cu, ZONE_LAYER_FOR( In13_Cu ),
    NETNAMES_LAYER_INDEX( In14_Cu ), PAD_COPPER_LAYER_FOR( In14_Cu ), VIA_COPPER_LAYER_FOR( In14_Cu ),
    CLEARANCE_LAYER_FOR( In14_Cu ), POINT_LAYER_FOR( In14_Cu ), In14_Cu, ZONE_LAYER_FOR( In14_Cu ),
    NETNAMES_LAYER_INDEX( In15_Cu ), PAD_COPPER_LAYER_FOR( In15_Cu ), VIA_COPPER_LAYER_FOR( In15_Cu ),
    CLEARANCE_LAYER_FOR( In15_Cu ), POINT_LAYER_FOR( In15_Cu ), In15_Cu, ZONE_LAYER_FOR( In15_Cu ),
    NETNAMES_LAYER_INDEX( In16_Cu ), PAD_COPPER_LAYER_FOR( In16_Cu ), VIA_COPPER_LAYER_FOR( In16_Cu ),
    CLEARANCE_LAYER_FOR( In16_Cu ), POINT_LAYER_FOR( In16_Cu ), In16_Cu, ZONE_LAYER_FOR( In16_Cu ),
    NETNAMES_LAYER_INDEX( In17_Cu ), PAD_COPPER_LAYER_FOR( In17_Cu ), VIA_COPPER_LAYER_FOR( In17_Cu ),
    CLEARANCE_LAYER_FOR( In17_Cu ), POINT_LAYER_FOR( In17_Cu ), In17_Cu, ZONE_LAYER_FOR( In17_Cu ),
    NETNAMES_LAYER_INDEX( In18_Cu ), PAD_COPPER_LAYER_FOR( In18_Cu ), VIA_COPPER_LAYER_FOR( In18_Cu ),
    CLEARANCE_LAYER_FOR( In18_Cu ), POINT_LAYER_FOR( In18_Cu ), In18_Cu, ZONE_LAYER_FOR( In18_Cu ),
    NETNAMES_LAYER_INDEX( In19_Cu ), PAD_COPPER_LAYER_FOR( In19_Cu ), VIA_COPPER_LAYER_FOR( In19_Cu ),
    CLEARANCE_LAYER_FOR( In19_Cu ), POINT_LAYER_FOR( In19_Cu ), In19_Cu, ZONE_LAYER_FOR( In19_Cu ),
    NETNAMES_LAYER_INDEX( In20_Cu ), PAD_COPPER_LAYER_FOR( In20_Cu ), VIA_COPPER_LAYER_FOR( In20_Cu ),
    CLEARANCE_LAYER_FOR( In20_Cu ), POINT_LAYER_FOR( In20_Cu ), In20_Cu, ZONE_LAYER_FOR( In20_Cu ),
    NETNAMES_LAYER_INDEX( In21_Cu ), PAD_COPPER_LAYER_FOR( In21_Cu ), VIA_COPPER_LAYER_FOR( In21_Cu ),
    CLEARANCE_LAYER_FOR( In21_Cu ), POINT_LAYER_FOR( In21_Cu ), In21_Cu, ZONE_LAYER_FOR( In21_Cu ),
    NETNAMES_LAYER_INDEX( In22_Cu ), PAD_COPPER_LAYER_FOR( In22_Cu ), VIA_COPPER_LAYER_FOR( In22_Cu ),
    CLEARANCE_LAYER_FOR( In22_Cu ), POINT_LAYER_FOR( In22_Cu ), In22_Cu, ZONE_LAYER_FOR( In22_Cu ),
    NETNAMES_LAYER_INDEX( In23_Cu ), PAD_COPPER_LAYER_FOR( In23_Cu ), VIA_COPPER_LAYER_FOR( In23_Cu ),
    CLEARANCE_LAYER_FOR( In23_Cu ), POINT_LAYER_FOR( In23_Cu ), In23_Cu, ZONE_LAYER_FOR( In23_Cu ),
    NETNAMES_LAYER_INDEX( In24_Cu ), PAD_COPPER_LAYER_FOR( In24_Cu ), VIA_COPPER_LAYER_FOR( In24_Cu ),
    CLEARANCE_LAYER_FOR( In24_Cu ), POINT_LAYER_FOR( In24_Cu ), In24_Cu, ZONE_LAYER_FOR( In24_Cu ),
    NETNAMES_LAYER_INDEX( In25_Cu ), PAD_COPPER_LAYER_FOR( In25_Cu ), VIA_COPPER_LAYER_FOR( In25_Cu ),
    CLEARANCE_LAYER_FOR( In25_Cu ), POINT_LAYER_FOR( In25_Cu ), In25_Cu, ZONE_LAYER_FOR( In25_Cu ),
    NETNAMES_LAYER_INDEX( In26_Cu ), PAD_COPPER_LAYER_FOR( In26_Cu ), VIA_COPPER_LAYER_FOR( In26_Cu ),
    CLEARANCE_LAYER_FOR( In26_Cu ), POINT_LAYER_FOR( In26_Cu ), In26_Cu, ZONE_LAYER_FOR( In26_Cu ),
    NETNAMES_LAYER_INDEX( In27_Cu ), PAD_COPPER_LAYER_FOR( In27_Cu ), VIA_COPPER_LAYER_FOR( In27_Cu ),
    CLEARANCE_LAYER_FOR( In27_Cu ), POINT_LAYER_FOR( In27_Cu ), In27_Cu, ZONE_LAYER_FOR( In27_Cu ),
    NETNAMES_LAYER_INDEX( In28_Cu ), PAD_COPPER_LAYER_FOR( In28_Cu ), VIA_COPPER_LAYER_FOR( In28_Cu ),
    CLEARANCE_LAYER_FOR( In28_Cu ), POINT_LAYER_FOR( In28_Cu ), In28_Cu, ZONE_LAYER_FOR( In28_Cu ),
    NETNAMES_LAYER_INDEX( In29_Cu ), PAD_COPPER_LAYER_FOR( In29_Cu ), VIA_COPPER_LAYER_FOR( In29_Cu ),
    CLEARANCE_LAYER_FOR( In29_Cu ), POINT_LAYER_FOR( In29_Cu ), In29_Cu, ZONE_LAYER_FOR( In29_Cu ),
    NETNAMES_LAYER_INDEX( In30_Cu ), PAD_COPPER_LAYER_FOR( In30_Cu ), VIA_COPPER_LAYER_FOR( In30_Cu ),
    CLEARANCE_LAYER_FOR( In30_Cu ), POINT_LAYER_FOR( In30_Cu ), In30_Cu, ZONE_LAYER_FOR( In30_Cu ),

    LAYER_PAD_BK_NETNAMES, NETNAMES_LAYER_INDEX( B_Cu ), PAD_COPPER_LAYER_FOR( B_Cu ), VIA_COPPER_LAYER_FOR( B_Cu ),
    CLEARANCE_LAYER_FOR( B_Cu ), POINT_LAYER_FOR( B_Cu ), B_Cu, ZONE_LAYER_FOR( B_Cu ), B_Mask,
    ZONE_LAYER_FOR( B_Mask ), B_SilkS, ZONE_LAYER_FOR( B_SilkS ), B_Paste, ZONE_LAYER_FOR( B_Paste ), B_Adhes,
    ZONE_LAYER_FOR( B_Adhes ), B_CrtYd, ZONE_LAYER_FOR( B_CrtYd ), B_Fab, ZONE_LAYER_FOR( B_Fab ),

    LAYER_ROUTER_PREVIEW_SHADOW,

    BITMAP_LAYER_FOR( Dwgs_User ), BITMAP_LAYER_FOR( Cmts_User ), BITMAP_LAYER_FOR( Eco1_User ),
    BITMAP_LAYER_FOR( Eco2_User ), BITMAP_LAYER_FOR( Edge_Cuts ), BITMAP_LAYER_FOR( Margin ),

    BITMAP_LAYER_FOR( User_1 ), BITMAP_LAYER_FOR( User_2 ), BITMAP_LAYER_FOR( User_3 ), BITMAP_LAYER_FOR( User_4 ),
    BITMAP_LAYER_FOR( User_5 ), BITMAP_LAYER_FOR( User_6 ), BITMAP_LAYER_FOR( User_7 ), BITMAP_LAYER_FOR( User_8 ),
    BITMAP_LAYER_FOR( User_9 ), BITMAP_LAYER_FOR( User_10 ), BITMAP_LAYER_FOR( User_11 ), BITMAP_LAYER_FOR( User_12 ),
    BITMAP_LAYER_FOR( User_13 ), BITMAP_LAYER_FOR( User_14 ), BITMAP_LAYER_FOR( User_15 ), BITMAP_LAYER_FOR( User_16 ),
    BITMAP_LAYER_FOR( User_17 ), BITMAP_LAYER_FOR( User_18 ), BITMAP_LAYER_FOR( User_19 ), BITMAP_LAYER_FOR( User_20 ),
    BITMAP_LAYER_FOR( User_21 ), BITMAP_LAYER_FOR( User_22 ), BITMAP_LAYER_FOR( User_23 ), BITMAP_LAYER_FOR( User_24 ),
    BITMAP_LAYER_FOR( User_25 ), BITMAP_LAYER_FOR( User_26 ), BITMAP_LAYER_FOR( User_27 ), BITMAP_LAYER_FOR( User_28 ),
    BITMAP_LAYER_FOR( User_29 ), BITMAP_LAYER_FOR( User_30 ), BITMAP_LAYER_FOR( User_31 ), BITMAP_LAYER_FOR( User_32 ),
    BITMAP_LAYER_FOR( User_33 ), BITMAP_LAYER_FOR( User_34 ), BITMAP_LAYER_FOR( User_35 ), BITMAP_LAYER_FOR( User_36 ),
    BITMAP_LAYER_FOR( User_37 ), BITMAP_LAYER_FOR( User_38 ), BITMAP_LAYER_FOR( User_39 ), BITMAP_LAYER_FOR( User_40 ),
    BITMAP_LAYER_FOR( User_41 ), BITMAP_LAYER_FOR( User_42 ), BITMAP_LAYER_FOR( User_43 ), BITMAP_LAYER_FOR( User_44 ),
    BITMAP_LAYER_FOR( User_45 ),

    BITMAP_LAYER_FOR( F_Cu ), BITMAP_LAYER_FOR( F_Mask ), BITMAP_LAYER_FOR( F_SilkS ), BITMAP_LAYER_FOR( F_Paste ),
    BITMAP_LAYER_FOR( F_Adhes ), BITMAP_LAYER_FOR( F_CrtYd ), BITMAP_LAYER_FOR( F_Fab ),

    BITMAP_LAYER_FOR( In1_Cu ), BITMAP_LAYER_FOR( In2_Cu ), BITMAP_LAYER_FOR( In3_Cu ), BITMAP_LAYER_FOR( In4_Cu ),
    BITMAP_LAYER_FOR( In5_Cu ), BITMAP_LAYER_FOR( In6_Cu ), BITMAP_LAYER_FOR( In7_Cu ), BITMAP_LAYER_FOR( In8_Cu ),
    BITMAP_LAYER_FOR( In9_Cu ), BITMAP_LAYER_FOR( In10_Cu ), BITMAP_LAYER_FOR( In11_Cu ), BITMAP_LAYER_FOR( In12_Cu ),
    BITMAP_LAYER_FOR( In13_Cu ), BITMAP_LAYER_FOR( In14_Cu ), BITMAP_LAYER_FOR( In15_Cu ), BITMAP_LAYER_FOR( In16_Cu ),
    BITMAP_LAYER_FOR( In17_Cu ), BITMAP_LAYER_FOR( In18_Cu ), BITMAP_LAYER_FOR( In19_Cu ), BITMAP_LAYER_FOR( In20_Cu ),
    BITMAP_LAYER_FOR( In21_Cu ), BITMAP_LAYER_FOR( In22_Cu ), BITMAP_LAYER_FOR( In23_Cu ), BITMAP_LAYER_FOR( In24_Cu ),
    BITMAP_LAYER_FOR( In25_Cu ), BITMAP_LAYER_FOR( In26_Cu ), BITMAP_LAYER_FOR( In27_Cu ), BITMAP_LAYER_FOR( In28_Cu ),
    BITMAP_LAYER_FOR( In29_Cu ), BITMAP_LAYER_FOR( In30_Cu ),

    BITMAP_LAYER_FOR( B_Cu ), BITMAP_LAYER_FOR( B_Mask ), BITMAP_LAYER_FOR( B_SilkS ), BITMAP_LAYER_FOR( B_Paste ),
    BITMAP_LAYER_FOR( B_Adhes ), BITMAP_LAYER_FOR( B_CrtYd ), BITMAP_LAYER_FOR( B_Fab ),

    LAYER_BOARD_OUTLINE_AREA,

    LAYER_DRAWINGSHEET
};


void ApplyPcbGalLayerOrder( KIGFX::VIEW* aView )
{
    for( int i = 0; (unsigned) i < sizeof( GAL_LAYER_ORDER ) / sizeof( int ); ++i )
    {
        int layer = GAL_LAYER_ORDER[i];
        KI_ASSERT( layer < KIGFX::VIEW::VIEW_MAX_LAYERS );

        // MW: Gross hack to make SetTopLayer bring the correct bitmap layer to
        // the top of the other bitmaps, but still below all the other layers
        if( layer >= LAYER_BITMAP_START && layer < LAYER_BITMAP_END )
            aView->SetLayerOrder( layer, i - KIGFX::VIEW::TOP_LAYER_MODIFIER, false );
        else
            aView->SetLayerOrder( layer, i, false );
    }

    // Drill symbol layers are not listed in the table above. Each one draws with the
    // documentation layer whose map owns it
    for( int i = 0; i < PCB_LAYER_ID_COUNT; ++i )
    {
        const PCB_LAYER_ID boardLayer = static_cast<PCB_LAYER_ID>( i );

        aView->SetLayerOrder( DRILL_SYMBOL_LAYER_FOR( boardLayer ),
                              aView->GetLayerOrder( boardLayer ), false );
    }

    aView->SortOrderedLayers();
}


void ApplyPcbGalLayerDeps( KIGFX::VIEW* aView )
{
    for( int layer : GAL_LAYER_ORDER )
    {
        KI_ASSERT( layer < KIGFX::VIEW::VIEW_MAX_LAYERS );

        if( IsCopperLayer( layer ) )
        {
            aView->SetRequired( ZONE_LAYER_FOR( layer ), layer );
            aView->SetRequired( PAD_COPPER_LAYER_FOR( layer ), layer );
            aView->SetRequired( VIA_COPPER_LAYER_FOR( layer ), layer );
            aView->SetRequired( CLEARANCE_LAYER_FOR( layer ), layer );
            aView->SetRequired( POINT_LAYER_FOR( layer ), layer );
            aView->SetRequired( BITMAP_LAYER_FOR( layer ), layer );
            aView->SetRequired( GetNetnameLayer( layer ), layer );
            aView->SetRequired( DRILL_SYMBOL_LAYER_FOR( layer ), layer );
        }
        else if( IsNonCopperLayer( layer ) )
        {
            aView->SetRequired( POINT_LAYER_FOR( layer ), layer );
            aView->SetRequired( ZONE_LAYER_FOR( layer ), layer );
            aView->SetRequired( BITMAP_LAYER_FOR( layer ), layer );
            aView->SetRequired( DRILL_SYMBOL_LAYER_FOR( layer ), layer );
        }
        else if( IsNetnameLayer( layer ) )
        {
            aView->SetLayerDisplayOnly( layer );
        }
    }

    aView->SetRequired( LAYER_PAD_NETNAMES, LAYER_PADS );

    // The anchor is sized from the zoom at draw time, so a cached copy scales with the view
    aView->SetLayerTarget( LAYER_ANCHOR, KIGFX::TARGET_NONCACHED );
    aView->SetLayerDisplayOnly( LAYER_ANCHOR );

    // Holes can be independent of their host objects (cf: printing drill marks)
    aView->SetRequired( LAYER_VIA_HOLES, LAYER_VIAS );
    aView->SetRequired( LAYER_VIA_HOLEWALLS, LAYER_VIAS );
    aView->SetRequired( LAYER_PAD_PLATEDHOLES, LAYER_PADS );
    aView->SetRequired( LAYER_PAD_HOLEWALLS, LAYER_PADS );
    aView->SetRequired( LAYER_NON_PLATEDHOLES, LAYER_PADS );

    // Via visibility
    aView->SetRequired( LAYER_VIA_MICROVIA, LAYER_VIAS );
    aView->SetRequired( LAYER_VIA_BLIND, LAYER_VIAS );
    aView->SetRequired( LAYER_VIA_BURIED, LAYER_VIAS );
    aView->SetRequired( LAYER_VIA_THROUGH, LAYER_VIAS );
    aView->SetRequired( LAYER_VIA_NETNAMES, LAYER_VIAS );
}


void SyncPcbLayersVisibility( KIGFX::VIEW& aView, const BOARD* aBoard, PCB_LAYER_ID aActiveLayer )
{
    // Load layer & elements visibility settings
    for( int i = 0; i < PCB_LAYER_ID_COUNT; ++i )
        aView.SetLayerVisible( i, aBoard->IsLayerVisible( PCB_LAYER_ID( i ) ) );

    for( GAL_LAYER_ID i = GAL_LAYER_ID_START; i < GAL_LAYER_ID_END; ++i )
        aView.SetLayerVisible( i, aBoard->IsElementVisible( i ) );

    // Via layers controlled by dependencies
    aView.SetLayerVisible( LAYER_VIA_MICROVIA, true );
    aView.SetLayerVisible( LAYER_VIA_BLIND, true );
    aView.SetLayerVisible( LAYER_VIA_BURIED, true );
    aView.SetLayerVisible( LAYER_VIA_THROUGH, true );

    // Always enable netname layers, as their visibility is controlled by layer dependencies
    for( int i = NETNAMES_LAYER_ID_START; i < NETNAMES_LAYER_ID_END; ++i )
        aView.SetLayerVisible( i, true );

    for( int i = LAYER_ZONE_START; i < LAYER_ZONE_END; i++ )
        aView.SetLayerVisible( i, true );

    for( int i = LAYER_PAD_COPPER_START; i < LAYER_PAD_COPPER_END; i++ )
        aView.SetLayerVisible( i, true );

    for( int i = LAYER_VIA_COPPER_START; i < LAYER_VIA_COPPER_END; i++ )
        aView.SetLayerVisible( i, true );

    // Holes draw their drill map symbols here. Whether anything appears is governed by the
    // documentation layer these depend on, not by this flag
    for( int i = LAYER_DRILL_SYMBOL_START; i < LAYER_DRILL_SYMBOL_END; i++ )
        aView.SetLayerVisible( i, true );

    // Clearance outlines show for the copper layer being edited alone. Every caller that applies a
    // board's visibility has to leave that one on, or a canvas switch or a layer preset drops the
    // outlines until the active layer next changes.
    for( int i = LAYER_CLEARANCE_START; i < LAYER_CLEARANCE_END; i++ )
        aView.SetLayerVisible( i, false );

    if( IsCopperLayer( aActiveLayer ) )
        aView.SetLayerVisible( CLEARANCE_LAYER_FOR( aActiveLayer ), true );

    for( int i = LAYER_POINT_START; i < LAYER_POINT_END; i++ )
        aView.SetLayerVisible( i, true );

    for( int i = LAYER_BITMAP_START; i < LAYER_BITMAP_END; i++ )
        aView.SetLayerVisible( i, true );

    for( int i = LAYER_UI_START; i < LAYER_UI_END; i++ )
        aView.SetLayerVisible( i, true );

    // Enable some layers that are GAL specific
    aView.SetLayerVisible( LAYER_PAD_PLATEDHOLES, true );
    aView.SetLayerVisible( LAYER_NON_PLATEDHOLES, true );
    aView.SetLayerVisible( LAYER_PAD_HOLEWALLS, true );
    aView.SetLayerVisible( LAYER_VIA_HOLES, true );
    aView.SetLayerVisible( LAYER_VIA_HOLEWALLS, true );
    aView.SetLayerVisible( LAYER_GP_OVERLAY, true );
    aView.SetLayerVisible( LAYER_SELECT_OVERLAY, true );
    aView.SetLayerVisible( LAYER_RATSNEST, true );
    aView.SetLayerVisible( LAYER_MARKER_SHADOWS, true );
    aView.SetLayerVisible( LAYER_DRC_HIGHLIGHTED, true );
    aView.SetLayerVisible( LAYER_ROUTER_PREVIEW_SHADOW, true );
    aView.SetLayerVisible( LAYER_ROUTER_PREVIEW_COLLISION, true );
}

#include <board_connected_item.h>

namespace KIGFX {
/// The drawing order of the layers, the top one first



PCB_VIEW::PCB_VIEW() :
    VIEW()
{
    // Set m_boundary to define the max area size. The default value is acceptable for Pcbnew
    // and Gerbview.
    // However, ensure this area has the right size (max size allowed by integer coordinates) in
    // case of the default value is changed. Could be a size depending on the drawing-sheet size.
    typedef std::numeric_limits<int> coord_limits;
    double pos = coord_limits::lowest() + coord_limits::epsilon();
    double size = static_cast<double>( coord_limits::max() - coord_limits::epsilon() )
                  - static_cast<double>( coord_limits::min() + coord_limits::epsilon() );
    m_boundary.SetOrigin( pos, pos );
    m_boundary.SetSize( size, size );
}


PCB_VIEW::~PCB_VIEW()
{
}


void PCB_VIEW::Add( KIGFX::VIEW_ITEM* aItem, int aDrawPriority )
{
    if( aItem->IsBOARD_ITEM() )
    {
        BOARD_ITEM* boardItem = static_cast<BOARD_ITEM*>( aItem );

        if( boardItem->Type() == PCB_FOOTPRINT_T )
        {
            static_cast<FOOTPRINT*>( boardItem )->RunOnChildren( std::bind( &PCB_VIEW::Add, this, _1, aDrawPriority ),
                                                                 RECURSE_MODE::NO_RECURSE );
        }
    }

    VIEW::Add( aItem, aDrawPriority );
}


void PCB_VIEW::Remove( KIGFX::VIEW_ITEM* aItem )
{
    if( aItem->IsBOARD_ITEM() )
    {
        BOARD_ITEM* boardItem = static_cast<BOARD_ITEM*>( aItem );

        if( boardItem->Type() == PCB_FOOTPRINT_T )
        {
            static_cast<FOOTPRINT*>( boardItem )->RunOnChildren( std::bind( &PCB_VIEW::Remove, this, _1 ),
                                                                 RECURSE_MODE::NO_RECURSE );
        }
    }

    VIEW::Remove( aItem );
}


void PCB_VIEW::Update( const KIGFX::VIEW_ITEM* aItem, int aUpdateFlags ) const
{
    if( aItem->IsBOARD_ITEM() )
    {
        const BOARD_ITEM* boardItem = static_cast<const BOARD_ITEM*>( aItem );

        if( boardItem->Type() == PCB_TABLECELL_T )
        {
            VIEW::Update( boardItem->GetParent() );
        }
        else
        {
            boardItem->RunOnChildren(
                    [this, aUpdateFlags]( BOARD_ITEM* child )
                    {
                        VIEW::Update( child, aUpdateFlags );
                    },
                    RECURSE_MODE::NO_RECURSE );
        }
    }

    VIEW::Update( aItem, aUpdateFlags );
}


void PCB_VIEW::Update( const KIGFX::VIEW_ITEM* aItem ) const
{
    PCB_VIEW::Update( aItem, KIGFX::ALL );
}


void PCB_VIEW::UpdateCollidingItems( const std::vector<BOX2I>& aStaleAreas,
                                     std::initializer_list<KICAD_T> aTypes )
{
    UpdateAllItemsConditionally(
            [&]( KIGFX::VIEW_ITEM* aItem ) -> int
            {
                if( aItem->IsBOARD_ITEM() )
                {
                    BOARD_ITEM* item = static_cast<BOARD_ITEM*>( aItem );

                    if( item->IsType( aTypes ) )
                    {
                        BOX2I itemBBox = item->GetBoundingBox();

                        for( const BOX2I& bbox : aStaleAreas )
                        {
                            if( itemBBox.Intersects( bbox ) )
                                return KIGFX::REPAINT;
                        }
                    }
                }

                return 0;
            } );
}


void PCB_VIEW::UpdateDisplayOptions( const PCB_DISPLAY_OPTIONS& aOptions )
{
    KIGFX::PCB_PAINTER*         painter  = static_cast<KIGFX::PCB_PAINTER*>( GetPainter() );
    KIGFX::PCB_RENDER_SETTINGS* settings = painter->GetSettings();

    settings->LoadDisplayOptions( aOptions );
}


void PCB_VIEW::SetDefaultLayerOrder()
{
    ApplyPcbGalLayerOrder( this );
}


void PCB_VIEW::SetDefaultLayerDeps( bool aCached, bool aRetainedScene )
{
    // Cairo keeps cached groups in screen coordinates, so caching makes no sense for it
    RENDER_TARGET target = aCached ? TARGET_CACHED : TARGET_NONCACHED;

    // Anything not cached is composited above the whole retained scene, which would put reference
    // images over the zones
    const RENDER_TARGET bitmapTarget = aRetainedScene ? TARGET_CACHED : TARGET_NONCACHED;

    for( int i = 0; i < VIEW::VIEW_MAX_LAYERS; i++ )
        SetLayerTarget( i, target );

    // A map's offset changes while its hole owners do not. Rebuilding every drilled pad and
    // via on each mouse event makes dragging scale with the board's hole count.
    for( int i = LAYER_DRILL_SYMBOL_START; i < LAYER_DRILL_SYMBOL_END; ++i )
        SetLayerTarget( i, TARGET_NONCACHED );

    for( int layer : GAL_LAYER_ORDER )
    {
        if( IsCopperLayer( layer ) || IsNonCopperLayer( layer ) )
            SetLayerTarget( BITMAP_LAYER_FOR( layer ), bitmapTarget );
    }

    ApplyPcbGalLayerDeps( this );

    // Use TARGET_OVERLAY for LAYER_CONFLICTS_SHADOW, it is for items
    // that may change while the view stays the same.
    SetLayerTarget( LAYER_CONFLICTS_SHADOW, TARGET_OVERLAY );

    // Constraint shadow drawn under item like locked-item shadow
    // kept on cached target not overlay and re-cached on set change
    SetLayerDisplayOnly( LAYER_LOCKED_ITEM_SHADOW );
    SetLayerDisplayOnly( LAYER_CONFLICTS_SHADOW );
    SetLayerDisplayOnly( LAYER_CONSTRAINT_SHADOW );
    SetLayerDisplayOnly( LAYER_BOARD_OUTLINE_AREA );

    SetLayerTarget( LAYER_SELECT_OVERLAY, TARGET_OVERLAY );
    SetLayerDisplayOnly( LAYER_SELECT_OVERLAY ) ;
    SetLayerTarget( LAYER_GP_OVERLAY, TARGET_OVERLAY );
    SetLayerDisplayOnly( LAYER_GP_OVERLAY ) ;
    // Non-cached so the clearance halo lands behind copper on every backend
    SetLayerTarget( LAYER_ROUTER_PREVIEW_SHADOW, TARGET_NONCACHED );
    SetLayerDisplayOnly( LAYER_ROUTER_PREVIEW_SHADOW );
    SetLayerTarget( LAYER_ROUTER_PREVIEW_COLLISION, TARGET_OVERLAY );
    SetLayerDisplayOnly( LAYER_ROUTER_PREVIEW_COLLISION );

    // A retained scene caches the board's ratsnest, see addRatsnest()
    const bool cachedRatsnest = aRetainedScene;

    SetLayerTarget( LAYER_RATSNEST, cachedRatsnest ? TARGET_CACHED : TARGET_OVERLAY );
    SetLayerDisplayOnly( LAYER_RATSNEST );

    // The canvas blends the cached ratsnest as on the legacy overlay
    if( cachedRatsnest )
        SetRequired( RATSNEST_VIEW_ITEM::LOCAL_LAYER, LAYER_RATSNEST );

    SetLayerTarget( LAYER_DRC_ERROR, TARGET_OVERLAY );
    SetLayerTarget( LAYER_DRC_WARNING, TARGET_OVERLAY );
    SetLayerTarget( LAYER_DRC_EXCLUSION, TARGET_OVERLAY );
    SetLayerTarget( LAYER_DRC_HIGHLIGHTED, TARGET_OVERLAY );
    SetLayerTarget( LAYER_MARKER_SHADOWS, TARGET_OVERLAY );
    SetLayerDisplayOnly( LAYER_MARKER_SHADOWS );

    // A retained scene keeps the sheet with the board rather than redrawing it on every pan
    SetLayerTarget( LAYER_DRAWINGSHEET, aRetainedScene ? TARGET_CACHED : TARGET_NONCACHED );
    SetLayerDisplayOnly( LAYER_DRAWINGSHEET ) ; // drawing sheet can't be selected
    SetLayerDisplayOnly( LAYER_GRID );          // grid can't be selected

    for( int i = LAYER_UI_START; i < LAYER_UI_END; ++i )
    {
        SetLayerTarget( i, TARGET_OVERLAY );
        SetLayerDisplayOnly( i );
    }
}


void PCB_VIEW::SetActiveLayerOnTop( PCB_LAYER_ID aLayer )
{
    ClearTopLayers();
    SetDefaultLayerOrder();
    SetTopLayer( aLayer );

    // Layers that should always have on-top attribute enabled
    const std::vector<int> layers = {
        LAYER_VIA_THROUGH,           LAYER_VIA_BLIND,                LAYER_VIA_BURIED,
        LAYER_VIA_MICROVIA,          LAYER_VIA_HOLES,                LAYER_VIA_HOLEWALLS,
        LAYER_PAD_PLATEDHOLES,       LAYER_PAD_HOLEWALLS,            LAYER_NON_PLATEDHOLES,
        LAYER_PAD_NETNAMES,          LAYER_VIA_NETNAMES,             LAYER_SELECT_OVERLAY,
        LAYER_GP_OVERLAY,            LAYER_ROUTER_PREVIEW_SHADOW,    LAYER_ROUTER_PREVIEW_COLLISION,
        LAYER_RATSNEST,              LAYER_ANCHOR,                   LAYER_DRC_HIGHLIGHTED,
        LAYER_DRC_ERROR,             LAYER_DRC_WARNING,              LAYER_DRC_EXCLUSION,
        LAYER_MARKER_SHADOWS,        LAYER_CONFLICTS_SHADOW,         LAYER_CONSTRAINT_SHADOW
    };

    for( auto layer : layers )
        SetTopLayer( layer );

    for( int i = LAYER_UI_START; i < LAYER_UI_END; i++ )
        SetTopLayer( i );

    // Extra layers that are brought to the top if a F.* or B.* is selected
    const std::vector<int> frontLayers = {
        F_Cu, F_Adhes, F_Paste, F_SilkS, F_Mask, F_Fab, F_CrtYd,
        LAYER_PAD_FR_NETNAMES, NETNAMES_LAYER_INDEX( F_Cu )
    };

    const std::vector<int> backLayers = {
        B_Cu, B_Adhes, B_Paste, B_SilkS, B_Mask, B_Fab, B_CrtYd,
        LAYER_PAD_BK_NETNAMES, NETNAMES_LAYER_INDEX( B_Cu )
    };

    const std::vector<int>* extraLayers = nullptr;

    // Bring a few more extra layers to the top depending on the selected board side
    if( IsFrontLayer( aLayer ) )
        extraLayers = &frontLayers;
    else if( IsBackLayer( aLayer ) )
        extraLayers = &backLayers;

    if( extraLayers )
    {
        for( auto layer : *extraLayers )
        {
            SetTopLayer( layer );

            if( layer < PCB_LAYER_ID_COUNT )
            {
                SetTopLayer( ZONE_LAYER_FOR( layer ) );
                SetTopLayer( PAD_COPPER_LAYER_FOR( layer ) );
                SetTopLayer( VIA_COPPER_LAYER_FOR( layer ) );
                SetTopLayer( CLEARANCE_LAYER_FOR( layer ) );
                SetTopLayer( POINT_LAYER_FOR( layer ) );
            }
        }

        // Move the active layer to the top of the stack but below all the overlay layers
        if( !IsCopperLayer( aLayer ) )
        {
            SetLayerOrder( aLayer, GetLayerOrder( LAYER_MARKER_SHADOWS ) + 1 );
            SetLayerOrder( ZONE_LAYER_FOR( aLayer ),
                                   GetLayerOrder( LAYER_MARKER_SHADOWS ) + 2 );
            SetLayerOrder( POINT_LAYER_FOR( aLayer ),
                                   GetLayerOrder( LAYER_MARKER_SHADOWS ) + 3 );

            // Fix up pad and via netnames to be below.  This is hacky, we need a rethink
            // of layer ordering...
            SetLayerOrder( LAYER_PAD_NETNAMES,
                                   GetLayerOrder( LAYER_MARKER_SHADOWS ) + 4 );
            SetLayerOrder( LAYER_VIA_NETNAMES,
                                   GetLayerOrder( LAYER_MARKER_SHADOWS ) + 5 );
        }
    }

    if( IsCopperLayer( aLayer ) )
    {
        SetTopLayer( ZONE_LAYER_FOR( aLayer ) );
        SetTopLayer( PAD_COPPER_LAYER_FOR( aLayer ) );
        SetTopLayer( VIA_COPPER_LAYER_FOR( aLayer ) );
        SetTopLayer( CLEARANCE_LAYER_FOR( aLayer ) );

        // Display labels for copper layers on the top
        SetTopLayer( GetNetnameLayer( aLayer ) );
    }

    SetTopLayer( POINT_LAYER_FOR( aLayer ) );
    SetTopLayer( BITMAP_LAYER_FOR( aLayer ) );
    EnableTopLayer( true );
    UpdateAllLayersOrder();
}


void PCB_VIEW::SetHighContrastLayer( PCB_LAYER_ID aLayer )
{
    // Set display settings for high contrast mode
    RENDER_SETTINGS* rSettings = GetPainter()->GetSettings();

    SetActiveLayerOnTop( aLayer );
    rSettings->SetActiveLayer( aLayer );

    rSettings->ClearHighContrastLayers();
    rSettings->SetLayerIsHighContrast( aLayer );

    if( IsCopperLayer( aLayer ) )
    {
        // Bring some other layers to the front in case of copper layers and make them colored
        // fixme do not like the idea of storing the list of layers here,
        // should be done in some other way I guess..
        int layers[] = {
                LAYER_CONFLICTS_SHADOW,
                GetNetnameLayer( aLayer ),
                LAYER_PAD_FR_NETNAMES, LAYER_PAD_BK_NETNAMES, LAYER_PAD_NETNAMES,
                LAYER_VIA_NETNAMES,
                PAD_COPPER_LAYER_FOR( aLayer ),
                VIA_COPPER_LAYER_FOR( aLayer ),
                ZONE_LAYER_FOR( aLayer ),
                BITMAP_LAYER_FOR( aLayer ),
                POINT_LAYER_FOR( aLayer ),
                LAYER_PAD_PLATEDHOLES, LAYER_PAD_HOLEWALLS, LAYER_NON_PLATEDHOLES,
                LAYER_VIA_THROUGH, LAYER_VIA_BLIND, LAYER_VIA_BURIED, LAYER_VIA_MICROVIA, LAYER_VIA_HOLES,
                LAYER_VIA_HOLEWALLS,
                LAYER_DRC_ERROR, LAYER_DRC_WARNING, LAYER_DRC_EXCLUSION, LAYER_MARKER_SHADOWS,
                LAYER_SELECT_OVERLAY, LAYER_GP_OVERLAY,
                LAYER_ROUTER_PREVIEW_SHADOW, LAYER_ROUTER_PREVIEW_COLLISION,
                LAYER_RATSNEST, LAYER_CURSOR,
                LAYER_ANCHOR,
                LAYER_LOCKED_ITEM_SHADOW,
                LAYER_CONSTRAINT_SHADOW
        };

        for( int i : layers )
            rSettings->SetLayerIsHighContrast( i );

        for( int i = LAYER_UI_START; i < LAYER_UI_END; ++i )
            rSettings->SetLayerIsHighContrast( i );

        // Pads should be shown too
        if( aLayer == B_Cu )
        {
            rSettings->SetLayerIsHighContrast( LAYER_FOOTPRINTS_BK );
        }
        else if( aLayer == F_Cu )
        {
            rSettings->SetLayerIsHighContrast( LAYER_FOOTPRINTS_FR );
        }
    }
}


void PCB_VIEW::SyncLayersVisibility( const BOARD* aBoard, PCB_LAYER_ID aActiveLayer )
{
    SyncPcbLayersVisibility( *this, aBoard, aActiveLayer );
}

void PCB_VIEW::ShowBoard( BOARD* aBoard, PROGRESS_REPORTER* aReporter )
{
    Clear();

    aBoard->CacheTriangulation( aReporter );

    // Collect all board items, expanding footprints into their children (pads, fields,
    // graphics, zones) which are individually registered in the VIEW for rendering and
    // selection. Then bulk-load all items in a single pass for efficient R-tree construction.
    std::vector<VIEW_ITEM*> viewItems;

    for( BOARD_ITEM* item : aBoard->GetItemSet() )
    {
        // Geometry-free items (constraints) are never rendered; VIEW::Add would stamp their
        // view data on an empty layer set and risk a later "already in a different view" assert.
        if( item->Type() == PCB_CONSTRAINT_T )
            continue;

        viewItems.push_back( item );

        if( item->Type() == PCB_FOOTPRINT_T )
        {
            static_cast<FOOTPRINT*>( item )->RunOnChildren(
                    [&viewItems]( BOARD_ITEM* child )
                    {
                        if( child->Type() != PCB_CONSTRAINT_T )
                            viewItems.push_back( child );
                    },
                    RECURSE_MODE::NO_RECURSE );
        }
    }

    AddBatch( viewItems );

    aBoard->UpdateBoardOutline();
    Add( aBoard->BoardOutline() );

    // Clear() removed the preview group: a new one for the board shown
    InitPreview();
}


void PCB_VIEW::LoadColors( const COLOR_SETTINGS* aSettings )
{
    static_cast<PCB_RENDER_SETTINGS*>( GetPainter()->GetSettings() )->LoadColors( aSettings );

    GetGAL()->SetGridColor( aSettings->GetColor( LAYER_GRID ) );
    GetGAL()->SetAxesColor( aSettings->GetColor( LAYER_GRID_AXES ) );
    GetGAL()->SetCursorColor( aSettings->GetColor( LAYER_CURSOR ) );
}


void PCB_VIEW::UpdateBoardLayerColor( int aLayer )
{
    UpdateLayerColor( aLayer );
    UpdateLayerColor( GetNetnameLayer( aLayer ) );

    // SMD pad net names take the color of their side's copper net names
    if( aLayer == F_Cu )
        UpdateLayerColor( LAYER_PAD_FR_NETNAMES );
    else if( aLayer == B_Cu )
        UpdateLayerColor( LAYER_PAD_BK_NETNAMES );

    if( IsPcbLayer( aLayer ) )
    {
        UpdateLayerColor( ZONE_LAYER_FOR( aLayer ) );
        UpdateLayerColor( POINT_LAYER_FOR( aLayer ) );
    }

    // Point crosses are cached on the point layer of their board layer
    if( aLayer == LAYER_POINTS )
    {
        for( int layer = 0; layer < PCB_LAYER_ID_COUNT; ++layer )
            UpdateLayerColor( POINT_LAYER_FOR( layer ) );
    }

    if( IsCopperLayer( aLayer ) )
    {
        UpdateLayerColor( VIA_COPPER_LAYER_FOR( aLayer ) );
        UpdateLayerColor( PAD_COPPER_LAYER_FOR( aLayer ) );
        UpdateLayerColor( CLEARANCE_LAYER_FOR( aLayer ) );

        // Blind via layer pairs and backdrill marks in holes take copper layer colors
        UpdateLayerColor( LAYER_VIA_HOLES );
        UpdateLayerColor( LAYER_VIA_HOLEWALLS );
        UpdateLayerColor( LAYER_PAD_HOLEWALLS );
    }
}


bool PCB_VIEW::UpdateNetHighlightColors( bool aWasEnabled, const std::set<int>& aWasNetcodes )
{
    auto*                settings = static_cast<PCB_RENDER_SETTINGS*>( GetPainter()->GetSettings() );
    const bool           isEnabled = settings->IsHighlightEnabled();
    const std::set<int>& isNetcodes = settings->GetHighlightNetCodes();

    if( aWasEnabled == isEnabled && ( !isEnabled || aWasNetcodes == isNetcodes ) )
        return false;

    const std::set<int>  none;
    const std::set<int>& before = aWasEnabled ? aWasNetcodes : none;
    const std::set<int>& after = isEnabled ? isNetcodes : none;
    std::set<int>        changed;

    std::set_symmetric_difference( before.begin(), before.end(), after.begin(), after.end(),
                                   std::inserter( changed, changed.end() ) );

    const bool switchedNets = aWasEnabled && isEnabled;

    // Chain members gain or lose the chain color as the highlight starts or stops matching the chain
    if( const std::set<int>& chainNets = settings->GetHighlightedNetChainNets();
        !chainNets.empty() && ( before == chainNets ) != ( after == chainNets ) )
    {
        changed.insert( chainNets.begin(), chainNets.end() );
    }

    // GetColor gives every unconnected item net -1, so only a full recolor reaches them all
    if( changed.contains( -1 )
        || ( !switchedNets && !( GetGAL()->HasRetainedScene() && settings->HasCanvasFadedLayers() ) ) )
    {
        UpdateAllLayersColor();
        return true;
    }

    if( !switchedNets )
    {
        UpdateLayersColor( false,
                           [settings]( int aLayer )
                           {
                               return !settings->IsHighlightFadedLayer( aLayer )
                                      && !settings->IgnoresNetHighlight( aLayer );
                           } );
    }

    // Queued one by one, as flagging through UpdateAllItemsConditionally makes the next update scan every item
    // GetColor reads the net only of items that report IsConnected(), so no dynamic_cast is needed
    for( VIEW_ITEM* item : *m_allItems )
    {
        if( !item || !item->IsBOARD_ITEM() || !static_cast<BOARD_ITEM*>( item )->IsConnected() )
            continue;

        if( changed.contains( static_cast<BOARD_CONNECTED_ITEM*>( item )->GetNetCode() ) )
            Update( item, COLOR );
    }

    // Selected items, such as a terminal pad with its emphasis box, redraw on the overlay only when it is dirty
    MarkTargetDirty( TARGET_OVERLAY );

    return false;
}
}

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2014 Jean-Pierre Charras, jp.charras at wanadoo.fr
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
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/**
 * @file layer_box_selector.cpp
 * LAYER_BOX_SELECTOR of the Qt build (see common/widgets/layer_box_selector.cpp).
 */

#include <widgets/layer_box_selector.h>

#include <layer_ids.h>
#include <qt_strings.h>
#include <ui_hooks.h>


LAYER_SELECTOR::LAYER_SELECTOR()
{
    m_layerhotkeys = true;
}


bool LAYER_SELECTOR::SetLayersHotkeys( bool value )
{
    m_layerhotkeys = value;
    return m_layerhotkeys;
}


LAYER_BOX_SELECTOR::LAYER_BOX_SELECTOR( wxWidgetArgCompat parent, wxWindowID id,
                                        const wxPoint& pos, const wxSize& size, int n,
                                        const wxString choices[] ) :
        wxBitmapComboBox( parent, id, wxEmptyString, pos, wxDefaultSize, wxArrayString(),
                          wxCB_READONLY ),
        LAYER_SELECTOR()
{
    // A read only list (wxCB_READONLY)
    setSizeAdjustPolicy( QComboBox::AdjustToContents );

    if( size.x > 0 && size.y > 0 )
        resize( size.x, size.y );

    for( int ii = 0; ii < n && choices; ++ii )
        addItem( ToQString( choices[ii] ) );
}


LAYER_BOX_SELECTOR::~LAYER_BOX_SELECTOR()
{
}


PCB_LAYER_ID LAYER_BOX_SELECTOR::GetLayerIDSelection() const
{
    if( currentIndex() < 0 )
    {
        // UNDEFINED_LAYER is not a valid layer ID
        if( count() > 0 )
            return ToLAYER_ID( itemData( 0 ).toInt() );

        return F_Cu;
    }

    return ToLAYER_ID( GetLayerSelection() );
}


int LAYER_BOX_SELECTOR::GetLayerSelection() const
{
    if( currentIndex() < 0 )
        return UNDEFINED_LAYER;

    return currentData().toInt();
}


int LAYER_BOX_SELECTOR::SetLayerSelection( int layer )
{
    int i = findData( layer );

    // Element (i) is not selected (or not found: no selection)
    if( currentIndex() != i )
        setCurrentIndex( i );

    return i;
}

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
 * @file wx_treebook.h
 * WX_TREEBOOK with Qt (include/widgets/wx_treebook.h with wxWidgets): the book of pages in a
 * tree of the compatibility layer (wxTreebook), with the pages made when they are first shown.
 */

#ifndef WX_TREEBOOK_H
#define WX_TREEBOOK_H

#include <functional>

#include <kicommon.h>
#include <wx/kiwx_gui.h>


class KIQT_COMMON_API WX_TREEBOOK : public wxTreebook
{
public:
    WX_TREEBOOK( QWidget* parent, int id, const wxPoint& pos = wxDefaultPosition,
                 const wxSize& size = wxDefaultSize, long style = 0,
                 const wxString& name = wxEmptyString );

    /// A page made by @a aLazyCtor when it is first shown.
    bool AddLazyPage( std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                      const wxString& text, bool bSelect = false, int imageId = -1 );

    bool AddLazySubPage( std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                         const wxString& text, bool bSelect = false, int imageId = -1 );

    /// A lazy page one level below the page at @a aPos, at the end of its children.
    bool InsertLazySubPage( size_t aPos, std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                            const wxString& text, bool bSelect = false, int imageId = -1 );

    /// The window of a page (made now if it is a lazy page).
    wxWindow* ResolvePage( size_t aPage );

    /**
     * The window of a page, made for the search of the pages: a lazy page made here takes no part
     * in the validation and in the transfers until it is shown (or given by ResolvePage()).
     */
    wxWindow* ResolvePageForSearch( size_t aPage );

    /// Delete the contents of a lazy page made for the search and never shown (made again later).
    void ReleasePageBuiltForSearch( size_t aPage );

    /// True if the page takes part in the validation and in the transfers.
    bool IsPageActive( size_t aPage ) const;

    bool IsLazyPage( size_t aPage ) const;

    /// True while the contents of a lazy page are made.
    bool IsBuildingPage() const { return m_buildingPage; }

    /// The page, or the contents of a lazy page (nullptr when not made yet).
    wxWindow* GetResolvedPage( size_t aPage );

    /// The position of the page aPage (or of the lazy page it is the contents of), else wxNOT_FOUND.
    int FindPage( const wxWindow* aPage )
    {
        for( size_t ii = 0; aPage && ii < GetPageCount(); ++ii )
        {
            if( GetPage( ii ) == aPage || GetResolvedPage( ii ) == aPage )
                return int( ii );
        }

        return wxNOT_FOUND;
    }

private:
    friend class LAZY_PAGE;

    bool m_resolvingForSearch = false;
    bool m_buildingPage = false;
};

#endif // WX_TREEBOOK_H

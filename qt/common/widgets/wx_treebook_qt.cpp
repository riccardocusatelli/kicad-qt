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
 * @file wx_treebook_qt.cpp
 * WX_TREEBOOK with Qt (common/widgets/wx_treebook.cpp with wxWidgets).
 */

#include <widgets/wx_treebook.h>

#include <scoped_set_reset.h>

#include <QShowEvent>
#include <QVBoxLayout>


/**
 * A page made when it is first shown: the panels of the paged dialogs are many, most of them
 * are never shown.
 */
class LAZY_PAGE : public wxPanel
{
public:
    LAZY_PAGE( WX_TREEBOOK* aBook, std::function<wxWindow*( wxWindow* aParent )> aLazyCtor ) :
            wxPanel( aBook, wxID_ANY ),
            m_book( aBook ),
            m_lazyCtor( std::move( aLazyCtor ) ),
            m_contents( nullptr ),
            m_active( false )
    {
        m_layout = new QVBoxLayout( this );
        m_layout->setContentsMargins( 0, 0, 0, 0 );
    }

    wxWindow* Resolve()
    {
        bool made = !m_contents;

        if( made )
            build();

        if( !m_active )
        {
            m_active = true;
            m_layout->addWidget( m_contents->GetHandle(), 1 );

            // A window made in a shown page is hidden until it is shown (and a hidden window
            // has no size in the layout): shown as the page, as wxWidgets does
            m_contents->GetHandle()->setVisible( !isHidden() );
            m_layout->activate();

            if( made )
                wxTransferDataToWindowCompat( m_contents->GetHandle() );
        }

        return m_contents;
    }

    /**
     * The contents made only to be read by the search.  They are not in the layout: the sizes of
     * the pages not shown would make the dialog grow while it searches.
     */
    wxWindow* ResolveForSearch()
    {
        if( !m_contents )
        {
            build();
            wxTransferDataToWindowCompat( m_contents->GetHandle() );

            // Some panels make their last controls in Show() (the swatches of the colours)
            m_contents->Show( true );
        }

        return m_contents;
    }

    void Release()
    {
        if( m_active || !m_contents )
            return;

        m_contents->Destroy();
        m_contents = nullptr;
    }

    bool IsActive() const { return m_active; }

    /// The contents of the page, nullptr when it was not made yet.
    wxWindow* Contents() const { return m_contents; }

    // The transfers of the page are the ones of its contents, once made
    bool TransferDataToWindow() override
    {
        return m_contents ? wxTransferDataToWindowCompat( m_contents->GetHandle() ) : true;
    }

    bool TransferDataFromWindow() override
    {
        return m_active ? wxTransferDataFromWindowCompat( m_contents->GetHandle() ) : true;
    }

    bool Validate() override
    {
        return m_active ? wxValidateCompat( m_contents->GetHandle() ) : true;
    }

    long GetContentsStyle() const
    {
        wxPanel* panel = dynamic_cast<wxPanel*>( m_contents );
        return panel ? panel->GetWindowStyle() : 0;
    }

protected:
    void showEvent( QShowEvent* aEvent ) override
    {
        Resolve();
        wxPanel::showEvent( aEvent );

        // The book shows its page with Show() in wxWidgets: the panels which do their work there
        // (the colour settings make their swatches)
        if( m_contents )
            m_contents->Show( true );
    }

private:
    void build()
    {
        SCOPED_SET_RESET building( m_book->m_buildingPage, true );
        m_contents = m_lazyCtor( this );
    }

    WX_TREEBOOK*                                  m_book;
    std::function<wxWindow*( wxWindow* aParent )> m_lazyCtor;

    QVBoxLayout* m_layout;
    wxWindow*    m_contents;
    bool         m_active; ///< Shown, or given for its edition: validated and transferred
};


WX_TREEBOOK::WX_TREEBOOK( QWidget* parent, int id, const wxPoint& pos, const wxSize& size,
                          long style, const wxString& name ) :
        wxTreebook( parent, id, pos, size, style, name )
{
}


bool WX_TREEBOOK::AddLazyPage( std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                               const wxString& text, bool bSelect, int imageId )
{
    return AddPage( new LAZY_PAGE( this, std::move( aLazyCtor ) ), text, bSelect, imageId );
}


bool WX_TREEBOOK::AddLazySubPage( std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                                  const wxString& text, bool bSelect, int imageId )
{
    return AddSubPage( new LAZY_PAGE( this, std::move( aLazyCtor ) ), text, bSelect, imageId );
}


bool WX_TREEBOOK::InsertLazySubPage( size_t aPos,
                                     std::function<wxWindow*( wxWindow* aParent )> aLazyCtor,
                                     const wxString& text, bool bSelect, int imageId )
{
    return InsertSubPage( aPos, new LAZY_PAGE( this, std::move( aLazyCtor ) ), text, bSelect,
                          imageId );
}


wxWindow* WX_TREEBOOK::GetResolvedPage( size_t aPage )
{
    wxWindow* page = GetPage( aPage );

    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( page ) )
        return lazyPage->Contents();

    return page;
}


wxWindow* WX_TREEBOOK::ResolvePage( size_t aPage )
{
    wxWindow* page = GetPage( aPage );

    // The pages made by the constructor of a page made for the search are for the search too
    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( page ) )
        return m_resolvingForSearch ? lazyPage->ResolveForSearch() : lazyPage->Resolve();

    return page;
}


wxWindow* WX_TREEBOOK::ResolvePageForSearch( size_t aPage )
{
    SCOPED_SET_RESET resolvingForSearch( m_resolvingForSearch, true );

    return ResolvePage( aPage );
}


void WX_TREEBOOK::ReleasePageBuiltForSearch( size_t aPage )
{
    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) )
        lazyPage->Release();
}


bool WX_TREEBOOK::IsPageActive( size_t aPage ) const
{
    if( LAZY_PAGE* lazyPage = dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) )
        return lazyPage->IsActive();

    return true;
}


bool WX_TREEBOOK::IsLazyPage( size_t aPage ) const
{
    return dynamic_cast<LAZY_PAGE*>( GetPage( aPage ) ) != nullptr;
}

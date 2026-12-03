/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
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
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/**
 * @file scopeguard.h
 * The scope guards of wxWidgets (wxON_BLOCK_EXIT*): a call made when the block that holds the
 * guard exits, unless the guard was dismissed.
 */

#pragma once

#include <utility>


class wxScopeGuardImplBase
{
public:
    void Dismiss() const { m_wasDismissed = true; }

protected:
    mutable bool m_wasDismissed = false;
};


typedef const wxScopeGuardImplBase& wxScopeGuard;


template <class F>
class wxKiwxScopeGuard : public wxScopeGuardImplBase
{
public:
    explicit wxKiwxScopeGuard( F aFunction ) : m_function( std::move( aFunction ) ) {}

    wxKiwxScopeGuard( wxKiwxScopeGuard&& aOther ) : m_function( std::move( aOther.m_function ) )
    {
        m_wasDismissed = aOther.m_wasDismissed;
        aOther.m_wasDismissed = true;
    }

    wxKiwxScopeGuard( const wxKiwxScopeGuard& ) = delete;
    wxKiwxScopeGuard& operator=( const wxKiwxScopeGuard& ) = delete;

    ~wxKiwxScopeGuard()
    {
        if( m_wasDismissed )
            return;

        try
        {
            m_function();
        }
        catch( ... )
        {
            // As wxWidgets: a guard never throws out of a destructor
        }
    }

private:
    F m_function;
};


template <class F, class... ARGS>
auto wxMakeGuard( F aFunction, ARGS... aArgs )
{
    auto call = [aFunction, aArgs...]() mutable { aFunction( aArgs... ); };
    return wxKiwxScopeGuard<decltype( call )>( std::move( call ) );
}


template <class OBJ, class METHOD, class... ARGS>
auto wxMakeObjGuard( OBJ& aObject, METHOD aMethod, ARGS... aArgs )
{
    auto call = [&aObject, aMethod, aArgs...]() mutable { ( aObject.*aMethod )( aArgs... ); };
    return wxKiwxScopeGuard<decltype( call )>( std::move( call ) );
}


#define wxKIWX_GUARD_CONCAT2( a, b ) a##b
#define wxKIWX_GUARD_CONCAT( a, b ) wxKIWX_GUARD_CONCAT2( a, b )
#define wxKIWX_GUARD_NAME wxKIWX_GUARD_CONCAT( wxScopeGuard_, __LINE__ )

#define wxON_BLOCK_EXIT0( f ) [[maybe_unused]] auto wxKIWX_GUARD_NAME = wxMakeGuard( f )
#define wxON_BLOCK_EXIT1( f, p1 ) [[maybe_unused]] auto wxKIWX_GUARD_NAME = wxMakeGuard( f, p1 )
#define wxON_BLOCK_EXIT2( f, p1, p2 ) [[maybe_unused]] auto wxKIWX_GUARD_NAME = wxMakeGuard( f, p1, p2 )

#define wxON_BLOCK_EXIT_OBJ0( o, m ) [[maybe_unused]] auto wxKIWX_GUARD_NAME = wxMakeObjGuard( o, &m )
#define wxON_BLOCK_EXIT_OBJ1( o, m, p1 )                                                           \
    [[maybe_unused]] auto wxKIWX_GUARD_NAME = wxMakeObjGuard( o, &m, p1 )
#define wxON_BLOCK_EXIT_OBJ2( o, m, p1, p2 )                                                       \
    [[maybe_unused]] auto wxKIWX_GUARD_NAME = wxMakeObjGuard( o, &m, p1, p2 )

#define wxON_BLOCK_EXIT_THIS0( m ) wxON_BLOCK_EXIT_OBJ0( *this, m )
#define wxON_BLOCK_EXIT_THIS1( m, p1 ) wxON_BLOCK_EXIT_OBJ1( *this, m, p1 )
#define wxON_BLOCK_EXIT_THIS2( m, p1, p2 ) wxON_BLOCK_EXIT_OBJ2( *this, m, p1, p2 )

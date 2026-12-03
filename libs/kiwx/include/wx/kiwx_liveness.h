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
 * @file kiwx_liveness.h
 * Which event handlers are alive, for the wx-free code that holds a wxEvtHandler* it cannot
 * define (kiwx has no GUI): the handlers of the GUI layer (wxcompat) register while they live,
 * and a KIWX_LIVENESS_REF tells whether the one it was given still does.
 */

#pragma once

#include <wx/defs.h>

#include <cstdint>

/// Record that aObject lives (called by the constructor of a GUI handler).
WXDLLIMPEXP_BASE void KiwxMarkAlive( const void* aObject );

/// Record that aObject is gone (called by its destructor).
WXDLLIMPEXP_BASE void KiwxMarkDead( const void* aObject );

/// The life of aObject: 0 when it is not alive, else a number no later life at its address shares.
WXDLLIMPEXP_BASE std::uint64_t KiwxLifeOf( const void* aObject );


/// A weak reference built on the registry: get() is null once the object is gone.
template <class T>
class KIWX_LIVENESS_REF
{
public:
    KIWX_LIVENESS_REF( T* aObject = nullptr ) :
            m_object( aObject ),
            m_life( aObject ? KiwxLifeOf( aObject ) : 0 )
    {
    }

    T* get() const
    {
        if( !m_object || !m_life )
            return nullptr;

        return KiwxLifeOf( m_object ) == m_life ? m_object : nullptr;
    }

private:
    T*            m_object;
    std::uint64_t m_life;
};

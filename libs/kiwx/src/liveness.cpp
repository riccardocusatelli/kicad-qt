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

#include <wx/kiwx_liveness.h>

#include <mutex>
#include <unordered_map>


namespace
{
struct REGISTRY
{
    std::mutex                                       mutex;
    std::unordered_map<const void*, std::uint64_t>   lives;
    std::uint64_t                                    next = 0;
};


REGISTRY& registry()
{
    static REGISTRY* s_registry = new REGISTRY();    // Never destroyed: handlers die at exit too
    return *s_registry;
}
}


void KiwxMarkAlive( const void* aObject )
{
    REGISTRY&                   reg = registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    reg.lives[aObject] = ++reg.next;
}


void KiwxMarkDead( const void* aObject )
{
    REGISTRY&                   reg = registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    reg.lives.erase( aObject );
}


std::uint64_t KiwxLifeOf( const void* aObject )
{
    REGISTRY&                   reg = registry();
    std::lock_guard<std::mutex> lock( reg.mutex );
    auto                        it = reg.lives.find( aObject );
    return it == reg.lives.end() ? 0 : it->second;
}

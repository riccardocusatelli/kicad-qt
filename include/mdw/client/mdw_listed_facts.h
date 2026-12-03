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
 * @file mdw_listed_facts.h
 * What the listing of a team library says of its members. The model code (ERC, kicad-cli) reads
 * it without the member index, a GUI object: the index provides the listings while it is linked.
 */

#ifndef MDW_LISTED_FACTS_H
#define MDW_LISTED_FACTS_H

#include <kicommon.h>
#include <mdw/client/mdw_baseline.h>
#include <mdw/client/mdw_library.h>
#include <mdw/client/mdw_lock.h>

#include <wx/string.h>

#include <functional>
#include <map>
#include <optional>


struct KICOMMON_API MDW_MEMBER_ENTRY
{
    MDW_LIBRARY_MEMBER member;
    MDW_LOCK_INFO      lock;
};


/// What the index holds of one library
struct KICOMMON_API MDW_LIBRARY_LISTING
{
    bool                                        team = false;
    const std::map<wxString, MDW_MEMBER_ENTRY>* members = nullptr; ///< By name, null until the library is listed
};


/**
 * What aListing says of the member aName placed or chosen with the content aDigest. It weighs the member's releases
 * as the placed-part check of Release Design does. Nothing for a library that is no team's. A library not listed
 * yet is UNVERIFIED, and a member the listing lacks is UNKNOWN, never checked in. An empty aDigest knows nothing of
 * the part and is UNKNOWN, as in the runtime.
 */
KICOMMON_API std::optional<MDW_PART_FACTS> MdwListedFacts( const MDW_LIBRARY_LISTING& aListing, const wxString& aName,
                                                           const wxString& aDigest );


/// MdwListedFacts for a part only chosen, which stands for the member's newest release
KICOMMON_API std::optional<MDW_PART_FACTS> MdwListedLatestFacts( const MDW_LIBRARY_LISTING& aListing,
                                                                 const wxString&            aName );


/**
 * True when a release of a symbol that names a footprint with aFacts needs the user's say-so, since the footprint was
 * never released or could not be checked. Other conditions only get a note.
 */
KICOMMON_API bool MdwReleaseNeedsConfirmation( const MDW_PART_FACTS& aFacts );


/// The listing of the aType library nicknamed aNickname, as the member index gives it
using MDW_TEAM_LISTING_PROVIDER = std::function<MDW_LIBRARY_LISTING( MDW_LIBRARY_TYPE aType, const wxString& aNickname )>;

/// Set by the member index (GUI) when it is linked
KICOMMON_API void MdwSetTeamListingProvider( MDW_TEAM_LISTING_PROVIDER aProvider );

/// The listing of the provider; nothing without one (kicad-cli)
KICOMMON_API std::optional<MDW_LIBRARY_LISTING> MdwTeamListing( MDW_LIBRARY_TYPE aType, const wxString& aNickname );

#endif // MDW_LISTED_FACTS_H

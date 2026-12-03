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

#include <mdw/client/mdw_listed_facts.h>

#include <mdw_runtime/mdw_member_facts.h>

#include <algorithm>
#include <mutex>

#include <wx/intl.h>


namespace
{
std::mutex&                 providerMutex() { static std::mutex s_mutex; return s_mutex; }
MDW_TEAM_LISTING_PROVIDER&  provider() { static MDW_TEAM_LISTING_PROVIDER s_provider; return s_provider; }
}


void MdwSetTeamListingProvider( MDW_TEAM_LISTING_PROVIDER aProvider )
{
    std::lock_guard<std::mutex> lock( providerMutex() );
    provider() = std::move( aProvider );
}


std::optional<MDW_LIBRARY_LISTING> MdwTeamListing( MDW_LIBRARY_TYPE aType, const wxString& aNickname )
{
    MDW_TEAM_LISTING_PROVIDER listing;

    {
        std::lock_guard<std::mutex> lock( providerMutex() );
        listing = provider();
    }

    if( !listing )
        return std::nullopt;

    return listing( aType, aNickname );
}


std::optional<MDW_PART_FACTS> MdwListedFacts( const MDW_LIBRARY_LISTING& aListing, const wxString& aName,
                                              const wxString& aDigest )
{
    if( !aListing.team )
        return std::nullopt;

    MDW_PART_FACTS facts;

    if( !aListing.members )
    {
        facts.statuses.push_back( kiapi::mdw::PPS_UNVERIFIED );
        facts.message = _( "Its library is not loaded yet" );
        return facts;
    }

    auto entry = aListing.members->find( aName );

    if( entry == aListing.members->end() )
    {
        facts.statuses.push_back( kiapi::mdw::PPS_UNKNOWN );
        facts.message = _( "Not checked in" );
        return facts;
    }

    const std::vector<MDW_MEMBER_RELEASE>& releases = entry->second.member.releases;
    std::vector<MDW_RELEASE_VIEW>          views;

    for( const MDW_MEMBER_RELEASE& release : releases )
    {
        views.push_back( { release.content_digest.utf8_string(),
                           release.state.category == MDW_LIFECYCLE_CATEGORY::RELEASED, release.published,
                           !release.state.not_for_new_designs } );
    }

    const MDW_MEMBER_VERDICT verdict = MdwWeighMember( views, aDigest.utf8_string() );

    if( aDigest.IsEmpty() && verdict.statuses.front() == kiapi::mdw::PPS_UNKNOWN )
        facts.message = _( "The placed part has no content fingerprint, so it cannot be compared" );

    if( !releases.empty() )
        facts.latest_revision_label = releases.back().label;

    if( verdict.matched >= 0 )
    {
        facts.matched_revision_id = releases[verdict.matched].revision_id;
        facts.matched_revision_label = releases[verdict.matched].label;
        facts.matched_state = releases[verdict.matched].state;
    }

    facts.statuses = verdict.statuses;

    return facts;
}


std::optional<MDW_PART_FACTS> MdwListedLatestFacts( const MDW_LIBRARY_LISTING& aListing, const wxString& aName )
{
    wxString digest;

    if( aListing.members )
    {
        if( auto entry = aListing.members->find( aName ); entry != aListing.members->end() )
        {
            if( !entry->second.member.releases.empty() )
                digest = entry->second.member.releases.back().content_digest;
        }
    }

    std::optional<MDW_PART_FACTS> facts = MdwListedFacts( aListing, aName, digest );

    // A tampered newest release has no digest to weigh, which is not the part's doing
    if( facts && digest.IsEmpty() && aListing.members && aListing.members->count( aName )
        && !aListing.members->at( aName ).member.releases.empty() )
    {
        facts->message = _( "The newest release has no content fingerprint, so it cannot be compared" );
    }

    return facts;
}


bool MdwReleaseNeedsConfirmation( const MDW_PART_FACTS& aFacts )
{
    return std::ranges::any_of( aFacts.statuses,
                                []( kiapi::mdw::PlacedPartStatus aStatus )
                                {
                                    return aStatus == kiapi::mdw::PPS_NEVER_RELEASED
                                           || aStatus == kiapi::mdw::PPS_UNVERIFIED
                                           || aStatus == kiapi::mdw::PPS_UNKNOWN;
                                } );
}

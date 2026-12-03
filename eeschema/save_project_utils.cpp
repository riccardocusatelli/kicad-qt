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

// The save-as relocation of the sheets, shared by the schematic editor (files-io.cpp) and the
// jobs (eeschema_jobs_handler.cpp)

#include <save_project_utils.h>

#include <wildcards_and_files_ext.h>

#include <gestfich.h>

#include <filesystem>

#include <core/ki_assert.h>
#include <core/ki_log.h>
#include <schematic.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <trace_helpers.h>
#include <wx/translation.h>


// Resolve a subsheet's absolute source and its Save As destination, left empty when it stays put
static bool saveAsSheetPaths( SCHEMATIC& aSchematic, SCH_SCREEN* aScreen, const wxFileName& aOldRoot,
                              const wxFileName& aNewRoot, bool aCopySubsheets, bool aIncludeExternSheets,
                              wxFileName& aSrc, wxFileName& aDest )
{
    if( aScreen == aSchematic.RootScreen() )
        return false;

    // The virtual root's screen only holds the top-level sheets and has no file of its own
    // A destination here would be a nameless path that callers turn into a stray ".kicad_sch"
    if( aScreen == aSchematic.Root().GetScreen() )
        return false;

    aSrc = aScreen->GetFileName();

    if( !aSrc.IsAbsolute() )
        aSrc.MakeAbsolute( aOldRoot.GetPath() );

    bool internalSheet = aSrc.GetPath().StartsWith( aOldRoot.GetPath() );

    aDest.Clear();

    if( aCopySubsheets && ( internalSheet || aIncludeExternSheets ) )
    {
        aDest = aSrc;

        if( internalSheet && aDest.MakeRelativeTo( aOldRoot.GetPath() ) )
            aDest.MakeAbsolute( aNewRoot.GetPath() );
        else
            aDest.Assign( aNewRoot.GetPath(), aDest.GetFullName() );
    }

    return true;
}


wxArrayString GetSaveAsOverwrittenFiles( SCHEMATIC& aSchematic, SCH_SCREENS& aScreens, const wxFileName& aOldRoot,
                                         const wxFileName& aNewRoot, bool aCopySubsheets, bool aIncludeExternSheets )
{
    wxArrayString files;

    for( size_t i = 0; i < aScreens.GetCount(); i++ )
    {
        SCH_SCREEN* screen = aScreens.GetScreen( i );

        KI_CHECK2( screen, continue );

        wxFileName src;
        wxFileName dest;

        if( !saveAsSheetPaths( aSchematic, screen, aOldRoot, aNewRoot, aCopySubsheets, aIncludeExternSheets, src,
                               dest ) )
        {
            continue;
        }

        // Legacy sheets are written under a new extension, which the conversion warning checks
        if( dest.GetExt() != FILEEXT::KiCadSchematicFileExtension || !dest.FileExists() )
            continue;

        // SameAs expands environment variables but the writer uses the literal path
        std::error_code ec;

        if( !std::filesystem::equivalent( ToFsPath( dest.GetFullPath() ), ToFsPath( src.GetFullPath() ), ec ) )
            files.Add( dest.GetFullPath() );
    }

    return files;
}


bool PrepareSaveAsFiles( SCHEMATIC& aSchematic, SCH_SCREENS& aScreens, const wxFileName& aOldRoot,
                         const wxFileName& aNewRoot, bool aSaveCopy, bool aCopySubsheets, bool aIncludeExternSheets,
                         std::unordered_map<SCH_SCREEN*, wxString>& aFilenameMap, wxString& aErrorMsg )
{
    SCH_SCREEN* screen;

    for( size_t i = 0; i < aScreens.GetCount(); i++ )
    {
        screen = aScreens.GetScreen( i );

        KI_CHECK2( screen, continue );

        wxFileName src;
        wxFileName dest;

        if( !saveAsSheetPaths( aSchematic, screen, aOldRoot, aNewRoot, aCopySubsheets, aIncludeExternSheets, src,
                               dest ) )
        {
            continue;
        }

        if( dest.IsOk() )
        {
            KI_LOG_TRACE( tracePathsAndFiles, wxS( "Moving schematic from '%s' to '%s'." ),
                        screen->GetFileName(), dest.GetFullPath() );

            if( !dest.DirExists() && !dest.Mkdir() )
            {
                aErrorMsg.Printf( _( "Folder '%s' could not be created.\n\n"
                                     "Make sure you have write permissions and try again." ),
                                 dest.GetPath() );
                return false;
            }

            if( aSaveCopy )
                aFilenameMap[screen] = dest.GetFullPath();
            else
                screen->SetFileName( dest.GetFullPath() );
        }
        else
        {
            if( aSaveCopy )
                aFilenameMap[screen] = wxString();

            screen->SetFileName( src.GetFullPath() );
        }
    }

    for( SCH_SHEET_PATH& sheet : aSchematic.Hierarchy() )
    {
        if( !sheet.Last()->IsTopLevelSheet() )
            sheet.MakeFilePathRelativeToParentSheet();
    }

    return true;
}

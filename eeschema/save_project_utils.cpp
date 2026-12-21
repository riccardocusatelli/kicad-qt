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

    // An absolute sheet path keeps any ".." from the file, and a bare prefix puts /p/design2 inside /p/design
    wxFileName normSrc( aSrc );
    normSrc.Normalize( wxPATH_NORM_DOTS );

    bool internalSheet = normSrc.GetPathWithSep().StartsWith( aOldRoot.GetPathWithSep() );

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


// Kept per parent because two parent files may hold the same sheet UUID
static SAVE_COPY_SHEET_FILES getSaveCopySheetFileNames( SCH_SCREENS& aScreens,
                                                        const std::unordered_map<SCH_SCREEN*, wxString>& aFilenameMap )
{
    SAVE_COPY_SHEET_FILES properties;

    auto mapped =
            [&]( SCH_SCREEN* aScreen )
            {
                auto it = aFilenameMap.find( aScreen );
                return it == aFilenameMap.end() ? wxString() : it->second;
            };

    for( size_t i = 0; i < aScreens.GetCount(); i++ )
    {
        SCH_SCREEN* parent = aScreens.GetScreen( i );

        if( !parent || mapped( parent ).IsEmpty() )
            continue;

        wxString parentDir = wxFileName( mapped( parent ) ).GetPath();

        for( SCH_ITEM* item : parent->Items().OfType( SCH_SHEET_T ) )
        {
            SCH_SHEET*  sheet = static_cast<SCH_SHEET*>( item );
            SCH_SCREEN* child = sheet->GetScreen();

            // Save As keeps an absolute reference as the user wrote it, and so does the copy
            if( !child || wxFileName( sheet->GetFileName() ).IsAbsolute() )
                continue;

            wxFileName childFn( mapped( child ) );

            // Every sheet the copy writes is in the current format, and one it skips stays where it is
            if( childFn.IsOk() )
                childFn.SetExt( FILEEXT::KiCadSchematicFileExtension );
            else
                childFn.Assign( child->GetFileName() );

            wxString absolute = childFn.GetFullPath();
            wxString reference = childFn.MakeRelativeTo( parentDir ) ? childFn.GetFullPath() : absolute;

            // A backslash is a legal name character on POSIX
            if( wxFileName::GetPathSeparator() == '\\' )
                reference.Replace( wxS( "\\" ), wxS( "/" ) );

            // A mandatory field drops leading whitespace and loading expands a leading tilde
            if( reference != reference.Strip( wxString::leading ) || reference.StartsWith( wxS( "~" ) ) )
                reference.Prepend( wxS( "./" ) );

            properties[parent][SCH_IO_KICAD_SEXPR::PropSheetFileName( sheet->m_Uuid )] = UTF8( reference );
        }
    }

    return properties;
}


// Return an error naming two sources that a Save As would write to the same file
static wxString getSaveAsCollision( SCHEMATIC& aSchematic, SCH_SCREENS& aScreens, const wxFileName& aOldRoot,
                                    const wxFileName& aNewRoot, bool aSaveCopy, bool aCopySubsheets,
                                    bool aIncludeExternSheets )
{
    std::map<std::filesystem::path::string_type, wxString> sources;
    wxString                                               error;

    auto reserve =
            [&]( wxFileName aTarget, const wxString& aSource )
            {
                // Legacy sheets are written under the new extension
                aTarget.SetExt( FILEEXT::KiCadSchematicFileExtension );

                // The writer follows symlinks, so resolve them before any ".." is squeezed out
                const std::filesystem::path path = ToFsPath( aTarget.GetFullPath() );
                std::error_code             ec;
                std::filesystem::path       key = std::filesystem::weakly_canonical( path, ec );

                if( ec )
                    key = path.lexically_normal();

                // Only case-insensitive paths take the wxString round trip, as native bytes may not decode
                if( !wxFileName::IsCaseSensitive() )
                    key = ToFsPath( FromFsPath( key ).Lower() );

                auto [it, inserted] = sources.emplace( key.native(), aSource );

                if( !inserted )
                {
                    error.Printf( _( "'%s' and '%s' would both be saved as '%s'." ), it->second, aSource,
                                  aTarget.GetFullPath() );
                }

                return inserted;
            };

    // The editor passes only the root's folder and checks before it renames the root screen
    wxString rootSource = aOldRoot.HasName() ? aOldRoot.GetFullPath() : aSchematic.RootScreen()->GetFileName();

    if( !reserve( aNewRoot, rootSource ) )
        return error;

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

        // A copy writes only the sheets it moves, while Save As also rewrites the ones left in place
        if( dest.IsOk() )
        {
            if( !reserve( dest, src.GetFullPath() ) )
                return error;
        }
        else if( !aSaveCopy && !reserve( src, src.GetFullPath() ) )
        {
            return error;
        }
    }

    return wxEmptyString;
}


bool PrepareSaveAsFiles( SCHEMATIC& aSchematic, SCH_SCREENS& aScreens, const wxFileName& aOldRoot,
                         const wxFileName& aNewRoot, bool aSaveCopy, bool aCopySubsheets, bool aIncludeExternSheets,
                         std::unordered_map<SCH_SCREEN*, wxString>& aFilenameMap, wxString& aErrorMsg,
                         SAVE_COPY_SHEET_FILES* aCopySheetFiles )
{
    SCH_SCREEN* screen;

    aErrorMsg = getSaveAsCollision( aSchematic, aScreens, aOldRoot, aNewRoot, aSaveCopy, aCopySubsheets,
                                    aIncludeExternSheets );

    if( !aErrorMsg.IsEmpty() )
        return false;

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

    // Capture before the normalisation below makes a cross-volume reference absolute
    if( aSaveCopy && aCopySheetFiles )
        *aCopySheetFiles = getSaveCopySheetFileNames( aScreens, aFilenameMap );

    for( SCH_SHEET_PATH& sheet : aSchematic.Hierarchy() )
    {
        if( !sheet.Last()->IsTopLevelSheet() )
            sheet.MakeFilePathRelativeToParentSheet();
    }

    return true;
}

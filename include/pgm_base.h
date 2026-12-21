/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2004-2015 Jean-Pierre Charras, jp.charras at wanadoo.fr
 * Copyright (C) 2008-2015 Wayne Stambaugh <stambaughw@gmail.com>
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
 * @file pgm_base.h
 * @brief see class PGM_BASE (the program services of the data model; the GUI part is
 *        PGM_GUI in pgm_gui.h)
 */

#ifndef  PGM_BASE_H_
#define  PGM_BASE_H_

#include <kicommon.h>
#include <libraries/library_preload_gate.h>
#include <singleton.h>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <map>
#include <mutex>
#include <memory>
#include <vector>
#include <search_stack.h>
#include <settings/environment.h>
#include <wx/filename.h>

class wxLocale;

class COMMON_SETTINGS;
class SETTINGS_MANAGER;
class LIBRARY_MANAGER;
class PGM_GUI;

class API_PLUGIN_MANAGER;
class KICAD_API_SERVER;
class MDW_FRAMEWORK;
class PGM_BASE;


/**
 * Keeps the workspace framework alive while held, so a worker thread may use it during shutdown.
 * Never hold one while waiting on the UI thread.
 */
class KICOMMON_API MDW_FRAMEWORK_LEASE
{
public:
    MDW_FRAMEWORK_LEASE() = default;
    MDW_FRAMEWORK_LEASE( MDW_FRAMEWORK_LEASE&& aOther ) noexcept;
    MDW_FRAMEWORK_LEASE( const MDW_FRAMEWORK_LEASE& ) = delete;
    MDW_FRAMEWORK_LEASE& operator=( const MDW_FRAMEWORK_LEASE& ) = delete;
    MDW_FRAMEWORK_LEASE& operator=( MDW_FRAMEWORK_LEASE&& ) = delete;
    ~MDW_FRAMEWORK_LEASE();

    MDW_FRAMEWORK* Get() const { return m_framework; }
    MDW_FRAMEWORK* operator->() const { return m_framework; }
    explicit       operator bool() const { return m_framework != nullptr; }

private:
    friend class PGM_BASE;

    PGM_BASE*      m_pgm = nullptr;
    MDW_FRAMEWORK* m_framework = nullptr;
};

/**
 * A small class to handle the list of existing translations.
 *
 * The locale translation is automatic.  The selection of languages is mainly for
 * maintainer's convenience.  To add a support to a new translation add a new item
 * to #LanguagesList[].
 */
struct KICOMMON_API LANGUAGE_DESCR
{
    /// wxWidgets locale identifier (See wxWidgets doc)
    int         m_WX_Lang_Identifier;

    /// KiCad identifier used in menu selection (See id.h)
    int         m_KI_Lang_Identifier;

    /// Labels used in menus
    wxString    m_Lang_Label;

    /// Set to true if the m_Lang_Label must not be translated
    bool        m_DoNotTranslate;
};


/**
 * An array containing all the languages that KiCad supports.
 */
KICOMMON_API extern LANGUAGE_DESCR LanguagesList[];

/**
 * The program (process) services available to all KiCad code, including the data model:
 * settings, libraries, environment variables, language, thread pool.
 *
 * PGM_BASE uses no GUI.  The editors' programs derive from PGM_GUI (pgm_gui.h), which adds the
 * wxApp, the splash screen, background job and notification UI, plugins and the GL context
 * manager.  kicad-cli derives from PGM_BASE directly.
 *
 * The functions are virtual so we can do cross module calls without linking to them.  This
 * is a "side-car" object with a back pointer into the wxAppConsole which initializes it.
 */
class KICOMMON_API PGM_BASE
{
public:
    PGM_BASE();
    virtual ~PGM_BASE();

    /**
     * @return the program as a GUI program (PGM_GUI), or nullptr.  A virtual function rather than
     *         a dynamic_cast: the type info of a class can differ between the modules (macOS).
     */
    virtual PGM_GUI* AsGui() { return nullptr; }

    /**
     * Builds the UTF8 based argv variable
     */
    void BuildArgvUtf8();

    BS::priority_thread_pool& GetThreadPool();

    virtual SETTINGS_MANAGER& GetSettingsManager() const { return *m_settings_manager; }

    virtual LIBRARY_MANAGER& GetLibraryManager() const { return *m_library_manager; }

    virtual COMMON_SETTINGS*  GetCommonSettings() const;

    /// The Managed Design Workspace framework, or null when this process hosts none or Preferences >
    /// Design Workspace is disabled. It owns backend processes, so it lives beside the API server and
    /// outlives editor frame recreation.
    MDW_FRAMEWORK* MdwFrameworkOrNull() const;

    /// True when Preferences > Design Workspace is on, in every process whether or not it hosts the framework
    bool MdwEnabled() const { return m_mdw_enabled.load(); }

    /// Follow Preferences > Design Workspace. In the host, off stops every backend as an exit does and on
    /// starts the framework
    void SetMdwEnabled( bool aEnabled );

    /// The framework for use off the UI thread, null like MdwFrameworkOrNull unless aGated is false
    MDW_FRAMEWORK_LEASE LeaseMdwFramework( bool aGated = true );

    /// Host the framework in this process. It is built now only if integration is on, so a user without a
    /// workspace pays for no backend scan or watch thread.
    void HostMdwFramework();

    /// Build the hosted framework on first use and restart backends that exit on their own. Null when this
    /// process hosts none. Setup calls this before integration is on, which is often why it is being opened.
    MDW_FRAMEWORK* StartMdwFramework();

    /// Stop every backend the framework started once its leases are returned. Call before the API server goes away.
    void DestroyMdwFramework();

    virtual void SetTextEditor( const wxString& aFileName );

    virtual bool IsKicadEnvVariableDefined() const               { return !m_kicad_env.IsEmpty(); }

    virtual const wxString& GetKicadEnvVariable() const          { return m_kicad_env; }

    virtual const wxString& GetExecutablePath() const;

    virtual wxLocale* GetLocale()                                { return m_locale; }

    virtual const wxString& GetPdfBrowserName() const            { return m_pdf_browser; }

    virtual void SetPdfBrowserName( const wxString& aFileName )  { m_pdf_browser = aFileName; }

    /**
     * @return true if the PDF browser is the default (system) PDF browser and false if the
     *         PDF browser is the preferred (selected) browser, else returns false if there
     *         is no selected browser.
     */
    virtual bool UseSystemPdfBrowser() const
    {
        return m_use_system_pdf_browser || m_pdf_browser.IsEmpty();
    }

    /**
     * Force the use of system PDF browser, even if a preferred PDF browser is set.
     */
    virtual void ForceSystemPdfBrowser( bool aFlg ) { m_use_system_pdf_browser = aFlg; }

    /**
     * Set the dictionary file name for internationalization.
     *
     * The files are in kicad/internat/xx or kicad/internat/xx_XX and are named kicad.mo
     *
     * @param aErrMsg is the string to return the error message it.
     * @param first_time must be set to true the first time this function is called,
     *                   false otherwise.
     * @return false if there was an error setting the language.
     */
    virtual bool SetLanguage( wxString& aErrMsg, bool first_time = false );

    /**
     * Set the default language without reference to any preferences.
     *
     * Can be used to set the language for dialogs that show before preferences are loaded.
     *
     * @param aErrMsg String to return the error message(s) in.
     * @return false if the language could not be set.
     */
    bool SetDefaultLanguage( wxString& aErrMsg );

    /**
     * Set in .m_language_id member the wxWidgets language identifier ID from the KiCad
     * menu id (internal menu identifier).
     *
     * @param menu_id The KiCad menuitem id (returned by Menu Event, when clicking on a
     *                 menu item)
     */
    virtual void SetLanguageIdentifier( int menu_id );

    /**
     * @return the wxWidgets language identifier Id of the language currently selected.
     */
    virtual int GetSelectedLanguageIdentifier() const { return m_language_id; }

    /**
     * @return the current selected language in rfc3066 format
     */
    virtual wxString GetLanguageTag();

    virtual void SetLanguagePath();

    /**
     * Read the PDF browser choice from the common configuration.
     */
    virtual void ReadPdfBrowserInfos();

    /**
     * Save the PDF browser choice to the common configuration.
     */
    virtual void WritePdfBrowserInfos();

    /**
     * Set the environment variable \a aName to \a aValue.
     *
     * This function first checks to see if the environment variable \a aName is already
     * defined.  If it is not defined, then the environment variable \a aName is set to
     * a value.  Otherwise, the environment variable is left unchanged.  This allows the user
     * to override environment variables for testing purposes.
     *
     * @param aName is a wxString containing the environment variable name.
     * @param aValue is a wxString containing the environment variable value.
     * @return true if the environment variable \a Name was set to \a aValue.
     */
    virtual bool SetLocalEnvVariable( const wxString& aName, const wxString& aValue );

    /**
     * Update the local environment with the contents of the current #ENV_VAR_MAP stored in the
     * #COMMON_SETTINGS.
     *
     * @see GetLocalEnvVariables()
     */
    virtual void SetLocalEnvVariables();

    virtual ENV_VAR_MAP& GetLocalEnvVariables() const;

    /**
     * Initialize this program.
     *
     * Initialize the process in a KiCad standard way using some generalized techniques:
     *  - Default paths (help, libs, bin) and configuration file names
     *  - Language and locale
     *  - fonts
     *
     * @note Do not initialize anything relating to DSOs or projects.
     *
     * @param aHeadless If true, run in headless mode (e.g. for unit tests)
     * Useful in application that do not use python, to disable python dependency at run time
     * @param aIsUnitTest indicates whether or not the running application is a unit test.
     * @return true if success, false if failure and program is to terminate.
     */
    virtual bool InitPgm( bool aHeadless = false, bool aIsUnitTest = false );

    /**
     * Map a program name (argv[0] basename, lowercased) to the freedesktop application id of
     * its installed .desktop launcher, e.g. "eeschema" -> "org.kicad.eeschema".
     *
     * @return the reverse-DNS application id, or an empty string for programs without a desktop
     *         launcher (pl_editor, kicad-cli) or on platforms that do not use desktop files.
     */
    static wxString DesktopAppIdForProgram( const wxString& aPgmName );

    const wxString& GetDesktopAppId() const { return m_desktopAppId; }

    // The PGM_* classes can have difficulties at termination if they
    // are not destroyed soon enough.  Relying on a static destructor can be
    // too late for the objects they contain.
    virtual void Destroy();

    /// Asks the design block preload of the GUI to stop (PGM_GUI); nothing without the GUI.
    virtual void CancelDesignBlockPreload() {}

    /// Waits for the design block preload of the GUI to end (PGM_GUI); nothing without the GUI.
    virtual void WaitForDesignBlockPreload() {}

    /// Records the code the application's run loop returned, which a fast exit still reports
    void SetRunResult( int aResult ) { m_runResult = aResult; }

    /**
     * Ends the process at once when a worker abandoned inside a native driver makes the rest of the teardown
     * unsafe, and returns otherwise.  The application calls it last in OnExit(), after OnPgmExit().
     */
    void ExitIfTeardownUnsafe();

    /**
     * Save the program (process) settings subset which are stored .kicad_common.
     */
    void SaveCommonSettings();

    /**
     * A exception handler to be used at the top level if exceptions bubble up that for.
     *
     * The purpose is to have a central place to log a wxWidgets error message and/or sentry report.
     *
     * @param aPtr Pass the std::current_exception() from within the catch block.
     * @param aUnhandled
     */
    void HandleException( std::exception_ptr aPtr, bool aUnhandled = false );

    /**
     * A common assert handler to be used between single_top and kicad.
     *
     * This lets us have a common set of assert handling, including triggering sentry reports.
     *
     * @param aFile the file path of the assert.
     * @param aLine the line number of the assert.
     * @param aFunc the function name the assert is within.
     * @param aCond the condition of the assert.
     * @param aMsg the attached assert message (can be empty).
     */
    void HandleAssert( const wxString& aFile, int aLine, const wxString& aFunc,
                       const wxString& aCond, const wxString& aMsg );

    /**
     * Determine if the application is running with a GUI.
     *
     * @return true if there is a GUI and false otherwise.
     */
    bool IsGUI();

    /**
     * Ask the user to confirm an action (yes / no).
     *
     * Non-interactive programs (kicad-cli) do not ask: the base implementation answers no.
     * PGM_GUI shows a question dialog.
     */
    virtual bool ConfirmAction( const wxString& aTitle, const wxString& aMessage );

    /**
     * Let the GUI process its pending events (repaint a report while a long task runs).
     * Nothing to do without GUI; PGM_GUI calls wxSafeYield().
     */
    virtual void SafeYield() {}

    /**
     * Return true while the operating system is closing the application because the user
     * session is ending, so close handlers can tell it apart from a close the user asked for.
     */
    bool IsSessionEnding() const { return m_sessionEnding; }

    /// The toolkit glue sets this while it handles a session-end request.
    void SetSessionEnding( bool aEnding ) { m_sessionEnding = aEnding; }

    bool m_Quitting;

protected:
    /// Load internal settings from #COMMON_SETTINGS.
    void loadCommonSettings();

    /// Trap all changes in here, simplifies debugging.
    void setLanguageId( int aId )       { m_language_id = aId; }

    /// Report an error that stops the program initialization.  PGM_GUI shows a message box.
    virtual void reportInitError( const wxString& aMessage );

    /// The program name: the executable name, lower case ("kicad" if unknown).
    wxString programName() const;

    /// Stop every backend and the client workers, then destroy the framework once its leases are returned
    void stopMdwFramework();

#ifdef KICAD_USE_SENTRY
    void     sentryInit();
    wxString sentryCreateUid();
#endif

protected:
    friend class MDW_FRAMEWORK_LEASE;

    std::unique_ptr<SETTINGS_MANAGER> m_settings_manager;
    std::unique_ptr<LIBRARY_MANAGER> m_library_manager;
    std::unique_ptr<MDW_FRAMEWORK>    m_mdw_framework;
    std::mutex                        m_mdw_mutex;
    std::atomic<MDW_FRAMEWORK*>       m_mdw_live = nullptr;   ///< m_mdw_framework once fully built
    bool                              m_mdw_host = false;
    std::atomic<bool>                 m_mdw_enabled = false;  ///< The preference, read on worker threads
    int                               m_mdw_leases = 0;
    std::condition_variable           m_mdw_drained;
    bool                              m_mdw_abandoned = false; ///< Shutdown left a workspace thread running
    bool                              m_git_abandoned = false; ///< Shutdown left a worker inside libgit2
    bool                              m_mdw_stopping = false;  ///< A stop is running, guarded by m_mdw_mutex

    wxString        m_kicad_env;              ///< The KICAD system environment variable.

    wxString        m_desktopAppId;           ///< freedesktop app id of this process, or empty.

    wxLocale*       m_locale;
    int             m_language_id;

    bool            m_use_system_pdf_browser;
    wxString        m_pdf_browser;            ///< Filename of the app selected for browsing PDFs.

    wxString        m_text_editor;
    bool            m_sessionEnding;          ///< Set while wx handles a session-end event.

    KICAD_SINGLETON m_singleton;

#ifdef KICAD_USE_SENTRY
    wxFileName      m_sentry_optin_fn;
    wxFileName      m_sentry_uid_fn;
    wxString        m_sentryUid;
#endif

    /**
     * argv parameters converted to utf8 form because wxWidgets has opinions.
     *
     * This will return argv as either force converted to ASCII in char* or wchar_t only.
     */
    char** m_argvUtf8;

    int m_argcUtf8;

    int m_runResult = 0;
};


/**
 * The global program "get" accessor.
 *
 * Set by the program with SetPgm(): common/single_top.cpp, kicad/kicad.cpp,
 * kicad/kicad_cli.cpp, scripting/kiway.i.
 */
KICOMMON_API extern PGM_BASE& Pgm();

/// Return a reference that can be nullptr when running a shared lib from a script, not from
/// a kicad app.
KICOMMON_API extern PGM_BASE* PgmOrNull();

KICOMMON_API extern void SetPgm( PGM_BASE* pgm );


#endif  // PGM_BASE_H_

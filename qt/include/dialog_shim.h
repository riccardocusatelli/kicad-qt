/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2012 SoftPLC Corporation, Dick Hollenbeck <dick@softplc.com>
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
 */


/**
 * @file dialog_shim.h
 * DIALOG_SHIM of the Qt build: the base of the dialogs of KiCad, on a QDialog.
 */

#ifndef DIALOG_SHIM_
#define DIALOG_SHIM_

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <kiqt.h>
#include <QDialog>

#include <wx/kiwx_gui.h>     // the wxWidgets API of the windows (wxcompat)

#include <kicommon.h>
#include <eda_units.h>
#include <kiway_holder.h>
#include <wx/defs.h>        // wxID_ codes (kiwx)
#include <wx/toplevel.h>    // the styles of the dialogs (kiwx)
#include <core/raii.h>

class QEventLoop;
class QPushButton;
class EDA_BASE_FRAME;
class UNIT_BINDER;


/**
 * Dialog helper object to sit in the inheritance tree between the dialogs of KiCad and
 * QDialog.
 *
 * It returns the codes of the buttons of KiCad (wxID_OK, wxID_CANCEL...) from ShowModal(), has
 * the quasi-modal mode of KiCad, and remembers the geometry of the dialog (with the same
 * settings as the wxWidgets build).
 */
class KIQT_COMMON_API DIALOG_SHIM : public wxWindowCompat<QDialog>, public KIWAY_HOLDER
{
public:
    DIALOG_SHIM( wxWidgetArgCompat aParent, const wxString& aTitle );

    /// The constructor of wxWidgets (the id, the position, the size and the style are not used).
    DIALOG_SHIM( wxWidgetArgCompat aParent, wxWindowID aId, const wxString& aTitle,
                 const wxPoint& aPos = wxDefaultPosition, const wxSize& aSize = wxDefaultSize,
                 long aStyle = 0, const wxString& aName = wxEmptyString ) :
            DIALOG_SHIM( aParent, aTitle )
    {
        m_initialSize = aSize;

        if( aSize.x > 0 && aSize.y > 0 )
            resize( aSize.x, aSize.y );
    }

    ~DIALOG_SHIM();

    /**
     * Set the window (usually a QLineEdit) that should be focused when the dialog is
     * shown.
     */
    void SetInitialFocus( wxWidgetArgCompat aWindow )
    {
        m_initialFocusTarget = aWindow;
    }

    /// The title of the dialog.
    void SetTitle( const wxString& aTitle );
    wxString GetTitle() const;

    /// The data of the dialog was modified: its title starts with a '*'.
    void OnModify();

    /// The title of the dialog without the mark of the modification.
    void ClearModify();

    /**
     * Show the dialog modally.
     *
     * @return the code given to EndModal() (wxID_OK, wxID_CANCEL...).
     */
    int ShowModal();

    /**
     * End the modal dialog with a return code.  With wxID_OK, the values of the controls are
     * validated and transferred first (the dialog stays open if they are not valid).
     */
    void EndModal( int aRetCode );

    /**
     * End the dialog (modal or quasi-modal) with a return code, without checking or transferring
     * the values of the controls.
     */
    void EndDialog( int aRetCode );

    int ShowQuasiModal();      // disable only the parent window, otherwise modal.

    void EndQuasiModal( int retCode );  // End quasi-modal mode

    bool IsQuasiModal() const { return m_qmodal_loop != nullptr; }

    /// End the dialog however it is shown (quasi-modal, modal or modeless).
    void EndDialogShim( int aReturnCode )
    {
        if( IsQuasiModal() )
            EndQuasiModal( aReturnCode );
        else
            EndDialog( aReturnCode );
    }

    /// The dialog is shown modally (ShowModal()).
    bool IsModal() const { return isModal() && isVisible(); }

    /**
     * A modal dialog (a file dialog...) shown over a quasi-modal one: the windows of Qt
     * handle the modality of both, nothing to do.
     */
    void PrepareForModalSubDialog() {}
    void CleanupAfterModalSubDialog() {}

    /// The code the dialog was ended with.
    int GetReturnCode() const { return m_returnCode; }
    void SetReturnCode( int aReturnCode ) { m_returnCode = aReturnCode; }

    /**
     * The keys pressed in the dialog or in its controls, before the controls (wxEVT_CHAR_HOOK):
     * Ctrl+U changes the user units; the other keys are skipped.
     */
    virtual void OnCharHook( wxKeyEvent& aEvt );

    EDA_UNITS GetUserUnits() const
    {
        return m_units;
    }

    /**
     * Set the labels of the standard buttons (OK, Cancel, Apply...) of the dialog, and make
     * them end it with their code.
     *
     * @param aLabels gives the labels of some buttons, by their code (wxID_OK...); the other
     *                ones get the standard labels of KiCad.
     */
    void SetupStandardButtons( std::map<int, wxString> aLabels = {} );

    /**
     * The standard buttons of the flags (wxOK, wxCANCEL, wxYES, wxNO, wxAPPLY, wxHELP), as
     * wxDialog::CreateStdDialogButtonSizer().
     */
    wxStdDialogButtonSizer* CreateStdDialogButtonSizer( long aFlags );

    /**
     * The standard buttons of the flags under a separator line, as
     * wxDialog::CreateSeparatedButtonSizer().
     */
    wxSizer* CreateSeparatedButtonSizer( long aFlags );

    /**
     * Opt out of control state saving.
     *
     * @param aWindow is the control to not save the state of.
     */
    void OptOut( wxWidgetArgCompat aWindow );

    /// The undo of a control is the one of the widget of Qt (wxWidgets: the undo of the dialog).
    void ExcludeFromControlUndoRedo( wxWidgetArgCompat aWindow ) {}

    /// Make the current text of @a aCtrl the one Escape restores (Escape restores no text here).
    void ResetEscapeText( wxWidgetArgCompat aCtrl ) {}

    /**
     * Register a UNIT_BINDER so that it can handle units in control state save/restore.
     */
    void RegisterUnitBinder( UNIT_BINDER* aUnitBinder, wxWidgetArgCompat aWindow );

    void UnregisterUnitBinder( UNIT_BINDER* aUnitBinder );

    /*
     * The data transfers of the dialog (TransferDataToWindow() each time the dialog is shown,
     * Validate() and TransferDataFromWindow() for OK and Apply) are the ones of wxWindow: by
     * default, the ones of the validators and of the panels of the dialog.
     */

    /**
     * Register a function updating the state of controls (enabled, shown, label): it is
     * called while the dialog is shown, when the user interacts with it, as the update UI
     * events of wxWidgets.
     */
    void RegisterUpdateUI( std::function<void()> aUpdate );

protected:
    /**
     * In all dialogs, we must call the same functions to fix minimal dlg size, the default
     * position and perhaps some other to do in all dialogs.
     *
     * It must be called from the constructor of derived classes, when all widgets are
     * initialized.
     */
    void finishDialogSettings();

    void showEvent( QShowEvent* aEvent ) override;

    void hideEvent( QHideEvent* aEvent ) override;
    void done( int aResult ) override;

    /**
     * Make a standard button end the dialog with its code (OK, Cancel, Yes, No, Save); Apply
     * keeps the values without closing; Help is left to the dialog.  The dialogs generated
     * from wxFormBuilder files call it for the buttons without handler.
     */
    void connectStandardButton( QPushButton* aButton, int aId );

    /**
     * What a standard button does without handler (its code is its "kicadStandardButtonId"
     * property): the default of the handlers of the standard buttons of the dialogs generated
     * from wxFormBuilder files, as the skipped events of wxWidgets.
     */
    void standardButtonClicked( QWidget* aSource );

    /**
     * Give the default action of wxDialog to the buttons OK, Cancel and Apply of the dialog that
     * nothing connected (the dialogs written by hand without SetupStandardButtons()): as with
     * wxWidgets, the click event goes up the parents of the button to the dialog, and the
     * standard action happens if no handler takes it.  Called when the dialog is shown.
     */
    void connectDefaultButtons();

    /// Set the size of the dialog in dialog units (the average size of a character / 4).
    void setSizeInDU( int x, int y ) { SetSize( ConvertDialogToPixels( wxSize( x, y ) ) ); }

    int horizPixelsFromDU( int x ) const { return ConvertDialogToPixels( wxSize( x, 0 ) ).x; }
    int vertPixelsFromDU( int y ) const { return ConvertDialogToPixels( wxSize( 0, y ) ).y; }

    /// The key of the dialog in the settings (the title, or m_hash_key).
    std::string dialogKey() const;

    /// Remember the geometry of the dialog.
    void saveGeometry();

    /// Show the dialog where it was (and with the size it had).
    void restoreGeometry();

    /// Keep the dialog in its screen: smaller when the screen is (but with its content when it
    /// fits), moved into it.
    void fitInScreen();

    /**
     * Forget the saved geometry of the dialog: the next time, the dialog has the size computed
     * from its layout.
     */
    void resetSize();

    /// The content of the dialog changed (wxWidgets): the widgets of Qt keep their own undo.
    void resetUndoRedoForNewContent( const wxWindowList& aChildren ) {}

    /// A control changed by the code (wxWidgets: a step of the undo of the dialog).
    void recordControlChange( wxWindow* aCtrl ) {}

    /**
     * Bring aCtrl into view before the undo of the dialog changes it (wxWidgets). The widgets of
     * Qt keep their own undo, so nothing calls it here.
     */
    virtual bool showHistoryControl( wxWindow* aCtrl ) { return true; }

    /// Forget the unit binders of a window and of its children.
    void unregisterUnitBinders( wxWindow* aWindow );

    /// Click the button @a aId if it is enabled and shown (wxDialog::EmulateButtonClickIfPresent()).
    bool EmulateButtonClickIfPresent( int aId );

    /// The code of the Escape key (wxID_CANCEL by default; wxID_ANY is wxID_CANCEL).
    void SetEscapeId( int aId ) { m_escapeId = aId; }
    int GetEscapeId() const { return m_escapeId == wxID_ANY ? wxID_CANCEL : m_escapeId; }

    /// The code of the Enter key (wxID_OK by default).
    void SetAffirmativeId( int aId ) { m_affirmativeId = aId; }
    int GetAffirmativeId() const { return m_affirmativeId; }

    EDA_UNITS              m_units;    // userUnits for display and parsing
    std::string            m_hash_key; // optional custom key for persistence

    /// Keep the size computed by the dialog instead of the saved one.
    bool                   m_useCalculatedSize = false;

    /// The dialog is larger than its screen (see fitInScreen()).
    bool                   m_boundedByScreen = false;

    /// The size given to the constructor.
    wxSize                 m_initialSize = wxDefaultSize;

    QWidget*               m_initialFocusTarget;
    QEventLoop*            m_qmodal_loop;  // points to nested event_loop, NULL means not qmodal
    QWidget*               m_qmodal_parent; // the window disabled by the quasi-modal mode

    EDA_BASE_FRAME*        m_parentFrame;

    int                    m_returnCode;
    int                    m_escapeId = wxID_ANY;
    int                    m_affirmativeId = wxID_OK;

    /**
     * The order of the keyboard focus in the dialog, if set by the derived class (applied when
     * the dialog is shown).
     */
    std::vector<QWidget*>             m_tabOrder;

    ///< The data of the dialog was modified (the m_modified of the windows of wxWidgets).
    bool                              m_modified = false;

    std::set<QWidget*>                m_optOut;
    std::map<QWidget*, UNIT_BINDER*>  m_unitBinders;
};

#endif  // DIALOG_SHIM_

// The wxWidgets compatibility layer of the Qt build: the frames of KiCad are EDA_BASE_FRAME
// (a QMainWindow), which stands for wxFrame.
#pragma once
#include <wx/kiwx_gui.h>
#include <eda_base_frame.h>

using wxFrame = EDA_BASE_FRAME;


/// Show a message in the status bar of aFrame (wxLogStatus( wxFrame*, ... )).
template <typename... ARGS>
void wxLogStatus( wxFrame* aFrame, const wxString& aFormat, ARGS&&... aArgs )
{
    if( aFrame )
        aFrame->SetStatusText( wxString::Format( aFormat, std::forward<ARGS>( aArgs )... ) );
}

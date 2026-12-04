/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2026 KiCad Developers, see AUTHORS.txt for contributors.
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
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef MDW_NNG_H
#define MDW_NNG_H

#include <nng/nng.h>

// nng 2 declares the protocols in nng.h and renames nng_close
#if NNG_MAJOR_VERSION < 2
#include <nng/protocol/reqrep0/rep.h>
#include <nng/protocol/reqrep0/req.h>
#endif


/// Initialise nng before its first use (nng 2; again: no effect).
inline void MdwNngInit()
{
#if NNG_MAJOR_VERSION >= 2
    nng_init( nullptr );
#endif
}


/// Send the message of an aio on a socket (nng 2 renamed nng_send_aio).
inline void MdwNngSendAio( nng_socket aSocket, nng_aio* aAio )
{
#if NNG_MAJOR_VERSION < 2
    nng_send_aio( aSocket, aAio );
#else
    nng_socket_send( aSocket, aAio );
#endif
}


/// Receive a message on a socket into an aio (nng 2 renamed nng_recv_aio).
inline void MdwNngRecvAio( nng_socket aSocket, nng_aio* aAio )
{
#if NNG_MAJOR_VERSION < 2
    nng_recv_aio( aSocket, aAio );
#else
    nng_socket_recv( aSocket, aAio );
#endif
}


/// Close an nng socket with nng 1 or nng 2.
inline int MdwNngClose( nng_socket aSocket )
{
#if NNG_MAJOR_VERSION < 2
    return nng_close( aSocket );
#else
    return nng_socket_close( aSocket );
#endif
}

#endif // MDW_NNG_H

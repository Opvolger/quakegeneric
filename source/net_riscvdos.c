/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/
// net_riscvdos.c -- the drivers for RISC-V DOS: UDP with dosudp.h of github.com/Opvolger/dos-jh7110,
// in place of net_none.c. As net_udp.c; the network starts when a game needs it
#include "quakedef.h"

#include "net_loop.h"
#include "net_dgrm.h"
#include "dosudp.h"

extern cvar_t hostname;

#define MAXSOCKETS 20

// this is what is in a qsockaddr
typedef struct
{
	short			family;
	unsigned short	port;
	byte			ip[4];
} address_t;

static struct net_udp_socket	*sockets[MAXSOCKETS];	// number 0 is for control: searching
static int						acceptsocket = -1;

#define A(a) ((address_t *)(a))

static char *UDP_AddrToString (struct qsockaddr *addr)
{
	static char	s[24];
	byte		*ip = A(addr)->ip;

	sprintf (s, "%d.%d.%d.%d:%d", ip[0], ip[1], ip[2], ip[3], A(addr)->port);
	return s;
}

static qboolean Start (int seconds)
{
	const char	*error = net_udp_start (seconds);
	byte		ip[4];

	if (error)
	{
		if (seconds)
			Con_Printf ("Network: %s\n", error);
		return false;
	}
	if (sockets[0])
		return true;
	sockets[0] = net_udp_open (0);
	net_udp_address (ip);
	sprintf (my_tcpip_address, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
	if (Q_strcmp (hostname.string, "UNNAMED") == 0)
		Cvar_Set ("hostname", va("dos-%d", ip[3]));
	return sockets[0] != NULL;
}

static int UDP_Init (void)
{
	if (COM_CheckParm ("-noudp") || !net_udp_driver ())
		return -1;
	Q_strcpy (my_tcpip_address, "not known yet");
	Start (0);
	tcpipAvailable = true;
	return 0;
}

static int UDP_OpenSocket (int port)
{
	int	i;

	if (!Start (5))
		return -1;
	for (i = 1; i < MAXSOCKETS && sockets[i]; i++)
		;
	if (i == MAXSOCKETS || !(sockets[i] = net_udp_open (port)))
		return -1;
	return i;
}

static int UDP_CloseSocket (int socket)
{
	if (sockets[socket])
		net_udp_close (sockets[socket]);
	sockets[socket] = NULL;
	return 0;
}

static void UDP_Listen (qboolean state)
{
	if (state && acceptsocket == -1)
	{
		acceptsocket = UDP_OpenSocket (net_hostport);
		if (acceptsocket == -1)
			Con_Printf ("Nobody can join: no network, or port %d is in use\n", net_hostport);
	}
	else if (!state && acceptsocket != -1)
	{
		UDP_CloseSocket (acceptsocket);
		acceptsocket = -1;
	}
}

static void UDP_Shutdown (void)
{
	int	i;

	acceptsocket = -1;
	for (i = 0; i < MAXSOCKETS; i++)
		UDP_CloseSocket (i);
}

static int UDP_Connect (int socket, struct qsockaddr *addr)
{
	return 0;
}

static int UDP_CheckNewConnections (void)
{
	return acceptsocket != -1 && net_udp_waiting (sockets[acceptsocket]) ? acceptsocket : -1;
}

static int UDP_Read (int socket, byte *buf, int len, struct qsockaddr *addr)
{
	unsigned	port;
	int			size;

	if (!sockets[socket])
		return 0;
	Q_memset (addr, 0, sizeof(*addr));
	size = net_udp_receive (sockets[socket], buf, len, A(addr)->ip, &port);
	A(addr)->port = port;
	return size < 0 ? 0 : size;
}

// a packet that cannot be sent is a lost packet: the other side does not get it, and Quake sends it again
static int UDP_Write (int socket, byte *buf, int len, struct qsockaddr *addr)
{
	if (sockets[socket])
		net_udp_send (sockets[socket], buf, len, A(addr)->ip, A(addr)->port);
	return len;
}

static int UDP_Broadcast (int socket, byte *buf, int len)
{
	byte	all[4];

	if (!Start (5))
		return -1;
	net_udp_broadcast (all);
	return net_udp_send (sockets[socket], buf, len, all, net_hostport);
}

// a number may miss its first parts, "40" is 192.168.1.40 for 192.168.1.x; :port may follow
static int UDP_GetAddrFromName (char *name, struct qsockaddr *addr)
{
	char	copy[128], *colon, *p;
	byte	ip[4], own[4];
	int		n, parts = 0;

	if (!Start (5) || strlen (name) >= sizeof(copy))
		return -1;
	strcpy (copy, name);
	Q_memset (addr, 0, sizeof(*addr));
	A(addr)->port = net_hostport;
	if ((colon = strchr (copy, ':')) != NULL)
	{
		*colon = 0;
		A(addr)->port = Q_atoi (colon + 1);
	}
	for (p = copy; parts < 4 && *p >= '0' && *p <= '9'; parts++)
	{
		for (n = 0; *p >= '0' && *p <= '9' && n < 256; p++)
			n = n * 10 + *p - '0';
		if (n > 255 || (*p && *p != '.'))
			break;
		ip[parts] = n;
		if (*p)
			p++;
	}
	if (*p || !parts)
		return net_udp_lookup (copy, A(addr)->ip) ? -1 : 0;
	net_udp_address (own);
	Q_memcpy (A(addr)->ip, own, 4);
	Q_memcpy (A(addr)->ip + 4 - parts, ip, parts);
	return 0;
}

static int UDP_StringToAddr (char *string, struct qsockaddr *addr)
{
	return UDP_GetAddrFromName (string, addr);
}

static int UDP_GetSocketAddr (int socket, struct qsockaddr *addr)
{
	Q_memset (addr, 0, sizeof(*addr));
	if (!sockets[socket])
		return -1;
	net_udp_address (A(addr)->ip);
	A(addr)->port = net_udp_port (sockets[socket]);
	return 0;
}

static int UDP_GetNameFromAddr (struct qsockaddr *addr, char *name)
{
	Q_strcpy (name, UDP_AddrToString (addr));
	return 0;
}

static int UDP_AddrCompare (struct qsockaddr *addr1, struct qsockaddr *addr2)
{
	if (memcmp (A(addr1)->ip, A(addr2)->ip, 4))
		return -1;
	return A(addr1)->port != A(addr2)->port;
}

static int UDP_GetSocketPort (struct qsockaddr *addr)
{
	return A(addr)->port;
}

static int UDP_SetSocketPort (struct qsockaddr *addr, int port)
{
	A(addr)->port = port;
	return 0;
}

net_driver_t net_drivers[MAX_NET_DRIVERS] =
{
	{
	"Loopback",
	false,
	Loop_Init,
	Loop_Listen,
	Loop_SearchForHosts,
	Loop_Connect,
	Loop_CheckNewConnections,
	Loop_GetMessage,
	Loop_SendMessage,
	Loop_SendUnreliableMessage,
	Loop_CanSendMessage,
	Loop_CanSendUnreliableMessage,
	Loop_Close,
	Loop_Shutdown
	},
	{
	"Datagram",
	false,
	Datagram_Init,
	Datagram_Listen,
	Datagram_SearchForHosts,
	Datagram_Connect,
	Datagram_CheckNewConnections,
	Datagram_GetMessage,
	Datagram_SendMessage,
	Datagram_SendUnreliableMessage,
	Datagram_CanSendMessage,
	Datagram_CanSendUnreliableMessage,
	Datagram_Close,
	Datagram_Shutdown
	}
};
int net_numdrivers = 2;

net_landriver_t	net_landrivers[MAX_NET_DRIVERS] =
{
	{
	"UDP",
	false,
	0,
	UDP_Init,
	UDP_Shutdown,
	UDP_Listen,
	UDP_OpenSocket,
	UDP_CloseSocket,
	UDP_Connect,
	UDP_CheckNewConnections,
	UDP_Read,
	UDP_Write,
	UDP_Broadcast,
	UDP_AddrToString,
	UDP_StringToAddr,
	UDP_GetSocketAddr,
	UDP_GetNameFromAddr,
	UDP_GetAddrFromName,
	UDP_AddrCompare,
	UDP_GetSocketPort,
	UDP_SetSocketPort
	}
};
int net_numlandrivers = 1;

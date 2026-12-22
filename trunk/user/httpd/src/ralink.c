/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston,
 * MA 02111-1307 USA
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <limits.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/klog.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <assert.h>
#include <dirent.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <linux/ethtool.h>
#include <linux/sockios.h>
#include <net/if_arp.h>

#include <iwlib.h>

#include "common.h"
#include <tw_ap.h>
#include "httpd.h"

/******************************************************************************************************************************************/

/* Dump leases in <tr><td>hostname</td><td>MAC</td><td>IP</td><td>expires</td></tr> format */
int
ej_lan_leases(int eid, webs_t wp, int argc, char **argv)
{
	/* dnsmasq ex: 43200 00:26:18:57:08:bc 192.168.1.105 mypc-3eaf6880a0 01:00:26:18:57:08:bc */

	FILE *fp = NULL;
	int ret = 0;
	int i;
	char buff[256], dh_lease[32], dh_mac[64], dh_ip[64], dh_host[64];
#if defined (USE_IPV6)
	int ip6_count = 0;
	struct in6_addr addr6;
#endif

	ret += websWrite(wp, "IPv4 Address       MAC Address          Host Name\n");
	//                    192.168.100.100    00:90:F5:XX:XX:XX    Padavan
	//                    ffff:ffff:ffff:0001:0000:0000:0000:0001 Padavan

	if (!(fp = fopen("/tmp/dnsmasq.leases", "r")))
		return ret;

	while (fgets(buff, sizeof(buff), fp)) {
		if (sscanf(buff, "%31s %63s %63s %63s %*s", dh_lease, dh_mac, dh_ip, dh_host) != 4)
			continue;

		if (strcmp(dh_lease, "duid") == 0)
			continue;

#if defined (USE_IPV6)
		if (inet_pton(AF_INET6, dh_ip, &addr6) != 0) {
			ip6_count++;
			continue;
		}
#endif
		strcat(dh_lease, " secs");

		if (!dh_host[0])
			strcpy(dh_host, "*");

		// convert MAC to upper case
		for (i=0; i<strlen(dh_mac); i++)
			dh_mac[i] = toupper(dh_mac[i]);

		ret += websWrite(wp, "%-19s", (dh_ip[0]!=0) ? dh_ip : " ");
		ret += websWrite(wp, "%-21s", (dh_mac[0]!=0) ? dh_mac : " " );
		ret += websWrite(wp, "%s\n",  dh_host);
	}
	fclose(fp);

#if defined (USE_IPV6)
	if (ip6_count < 1)
		return ret;

	ret += websWrite(wp, "\nIPv6 Address                            Host Name\n");
	//                      ffff:ffff:ffff:0001:0000:0000:0000:0001 Padavan

	fp = fopen("/tmp/dnsmasq.leases", "r");
	if (fp) {
		while (fgets(buff, sizeof(buff), fp)) {
			if (sscanf(buff, "%31s %63s %63s %63s %*s", dh_lease, dh_mac, dh_ip, dh_host) != 4)
				continue;

			if (strcmp(dh_lease, "duid") == 0)
				continue;

			if (inet_pton(AF_INET6, dh_ip, &addr6) == 0)
				continue;

			strcat(dh_lease, " secs");

			if (!dh_host[0])
				strcpy(dh_host, "*");

			ret += websWrite(wp, "%-40s", (dh_ip[0]!=0) ? dh_ip : " ");
			ret += websWrite(wp, "%s\n",  dh_host);
		}
		fclose(fp);
	}
#endif

	return ret;
}

int
ej_vpns_leases(int eid, webs_t wp, int argc, char **argv)
{
	FILE *fp;
	int ret = 0, i_clients = 0;
	char ifname[16], addr_l[64], addr_r[64], peer_name[64];

	ret += websWrite(wp, "#  IP Local         IP Remote        Login          NetIf\n");

	if (!(fp = fopen("/tmp/vpns.leases", "r"))) {
		return ret;
	}

	while (fscanf(fp, "%15s %63s %63s %63[^\n]\n", ifname, addr_l, addr_r, peer_name) == 4) 
	{
		i_clients++;
		ret += websWrite(wp, "%-3u", i_clients);
		ret += websWrite(wp, "%-17s", addr_l);
		ret += websWrite(wp, "%-17s", addr_r);
		ret += websWrite(wp, "%-15s", peer_name);
		ret += websWrite(wp, "%s\n",  ifname);
	}
	fclose(fp);

	return ret;
}

int is_hwnat_loaded()
{
#if defined (USE_HW_NAT)
	DIR *dir_to_open = NULL;
	FILE *fp;
	char offload_val[32];

	dir_to_open = opendir("/sys/module/hw_nat");
	if (dir_to_open)
	{
		closedir(dir_to_open);
		fp = fopen("/sys/module/hw_nat/parameters/wifi_offload", "r");
		if (fp) {
			offload_val[0] = 0;
			fgets(offload_val, sizeof(offload_val), fp);
			fclose(fp);
			if (strlen(offload_val) > 0)
				offload_val[strlen(offload_val) - 1] = 0; /* get rid of '\n' */

			if (offload_val[0] == 'Y' || offload_val[0] == '1')
				return 2;
		}

		return 1;
	}
#endif
	return 0;
}

/* Dump NAT table <tr><td>destination</td><td>MAC</td><td>IP</td><td>expires</td></tr> format */
int
ej_nat_table(int eid, webs_t wp, int argc, char **argv)
{
	FILE *fp;
	int ret, sw_mode;
	char line[256], tmp[256], target[16], proto[16], src[24], dst[24];
	char *range, *host, *port, *ptr, *val;
	char *nat_argv[] = {"iptables", "-t", "nat", "-nxL", NULL};

	ret = 0;
	sw_mode = nvram_get_int("sw_mode");

#if defined (USE_HW_NAT)
	if (sw_mode == 1 || sw_mode == 4) {
		const char *hwnat_status = "Disabled";
		int i_loaded = is_hwnat_loaded();

		if (i_loaded == 2)
#if defined(USE_WWAN_HW_NAT)
			hwnat_status = "Enabled, IPoE/PPPoE offload [WAN/WWAN]<->[LAN/WLAN]";
#else
			hwnat_status = "Enabled, IPoE/PPPoE offload [WAN]<->[LAN/WLAN]";
#endif
		else if (i_loaded == 1)
			hwnat_status = "Enabled, IPoE/PPPoE offload [WAN]<->[LAN]";

		ret += websWrite(wp, "Hardware NAT/Routing: %s\n", hwnat_status);
	}
#endif

	if (sw_mode == 1) {
//		ret += websWrite(wp, "Software QoS: %s\n", nvram_match("qos_enable", "1") ? "Enabled": "Disabled");
		ret += websWrite(wp, "\n");

		ret += websWrite(wp, "Port Forwards List\n");
		ret += websWrite(wp, "----------------------------------------\n");
		ret += websWrite(wp, "Source             Proto  Port Range  Redirect to     Local port\n");
//                                    255.255.255.255/24 other  65535:65535 255.255.255.255 65535:65535

//		ret += websWrite(wp, "Source             Destination        Proto Port Range  Redirect to     Local port\n");
//                                    255.255.255.255/24 255.255.255.255/24 other 65535:65535 255.255.255.255 65535:65535

		_eval(nat_argv, ">/tmp/nat.log", 3, NULL);

		fp = fopen("/tmp/nat.log", "r");
		if (fp == NULL)
			return ret;

		while (fgets(line, sizeof(line), fp) != NULL) {
			tmp[0] = 0;
			if (sscanf(line,
			    "%15s%*[ \t]"		// target
			    "%15s%*[ \t]"		// prot
			    "%*s%*[ \t]"		// opt
			    "%18s%*[ \t]"		// source
			    "%18s%*[ \t]"		// destination
			    "%255[^\n]",		// options
			    target, proto, src, dst, tmp) < 4)
				continue;

			if (strcmp(target, "DNAT"))
				continue;

			for (ptr = proto; *ptr; ptr++)
				*ptr = toupper(*ptr);

			if (!strcmp(src, "0.0.0.0/0"))
				strcpy(src, "ALL");

			if (!strcmp(dst, "0.0.0.0/0"))
				strcpy(dst, "ALL");

			port = host = range = "";
			ptr = tmp;
			while ((val = strsep(&ptr, " ")) != NULL) {
				if (strncmp(val, "dpt:", 4) == 0)
					range = val + 4;
				else if (strncmp(val, "dpts:", 5) == 0)
					range = val + 5;
				else if (strncmp(val, "to:", 3) == 0) {
					port = host = val + 3;
					strsep(&port, ":");
				}
			}

			ret += websWrite(wp,
				"%-18s %-6s %-11s %-15s %-11s\n",
				src, proto, range, host, port ? : range);
		}
		fclose(fp);
	}

	return ret;
}

int
ej_route_table(int eid, webs_t wp, int argc, char **argv)
{
	char buff[256];
	int  nl = 0 ;
	struct in_addr dest;
	struct in_addr gw;
	struct in_addr mask;
	int flgs, ref, use, metric, ret;
	char flags[4];
	unsigned long int d,g,m;
	char sdest[16], sgw[16];
	FILE *fp;

	ret = 0;
	ret += websWrite(wp, "Destination     Gateway         Genmask         Flags Metric Ref    Use Iface\n");

	if (!(fp = fopen("/proc/net/route", "r"))) return 0;

	while (fgets(buff, sizeof(buff), fp) != NULL )
	{
		if (nl)
		{
			int ifl = 0;
			while (buff[ifl]!=' ' && buff[ifl]!='\t' && buff[ifl]!='\0')
				ifl++;
			buff[ifl]=0;    /* interface */
			if (sscanf(buff+ifl+1, "%lx%lx%d%d%d%d%lx",
			   &d, &g, &flgs, &ref, &use, &metric, &m)!=7) {
				//error_msg_and_die( "Unsuported kernel route format\n");
				//continue;
			}

			ifl = 0;	/* parse flags */
			if (flgs&1)
				flags[ifl++]='U';
			if (flgs&2)
				flags[ifl++]='G';
			if (flgs&4)
				flags[ifl++]='H';
			flags[ifl]=0;
			dest.s_addr = d;
			gw.s_addr   = g;
			mask.s_addr = m;
			strcpy(sdest,  (dest.s_addr==0 ? "default" :
					inet_ntoa(dest)));
			strcpy(sgw,    (gw.s_addr==0   ? "*"       :
					inet_ntoa(gw)));

			ret += websWrite(wp, "%-16s%-16s%-16s%-6s%-6d %-2d %7d %s\n",
				sdest, sgw, inet_ntoa(mask), flags, metric, ref, use, buff);
		}
		nl++;
	}
	fclose(fp);

	return ret;
}

int
ej_conntrack_table(int eid, webs_t wp, int argc, char **argv)
{
	FILE *fp;
	int ret;
	char buff[1024], ipv[16], proto[16], state[32], src[64], dst[64], sport[8], dport[8];

	ret = 0;
	ret += websWrite(wp, "Proto   Source Address & Port                           Destination Address & Port\n");
	//                    tcp     222.222.222.222:65535                           222.222.222.222:65535
	//                    tcp     [ffff:ffff:ffff:0001:0000:0000:0000:0001]:65535 [ffff:ffff:ffff:0001:0000:0000:0000:0001]:65535

	if (!(fp = fopen("/proc/net/nf_conntrack", "r"))) return 0;

	while (fgets(buff, sizeof(buff), fp) != NULL) {
		if (sscanf(buff, "%15s %*s %15s", ipv, proto) < 2)
			continue;

		if (strcmp(proto, "tcp") == 0 || strcmp(proto, "sctp") == 0) {
			if (sscanf(buff, "%*s %*s %*s %*s %*s %31s src=%63s dst=%63s sport=%7s dport=%7s", state, src, dst, sport, dport) < 5)
				continue;
			if (strcmp(state, "ESTABLISHED") != 0)
				continue;
		} else {
			if (sscanf(buff, "%*s %*s %*s %*s %*s src=%63s dst=%63s sport=%7s dport=%7s", src, dst, sport, dport) < 4)
				continue;
		}
#if defined (USE_IPV6)
		if (strcmp(ipv, "ipv6") == 0) {
			struct in6_addr addr6;
			if (inet_pton(AF_INET6, src, &addr6) == 1) {
				inet_ntop(AF_INET6, &addr6, src+1, sizeof(src)-1);
				src[0] = '[';
				strcat(src, "]");
			}
			if (inet_pton(AF_INET6, dst, &addr6) == 1) {
				inet_ntop(AF_INET6, &addr6, dst+1, sizeof(dst)-1);
				dst[0] = '[';
				strcat(dst, "]");
			}
		}
#endif
		strcat(src, ":");
		strcat(src, sport);
		strcat(dst, ":");
		strcat(dst, dport);
		ret += websWrite(wp, "%-8s%-48s%s\n", proto, src, dst);
	}

	fclose(fp);

	return ret;
}


/************************ CONSTANTS & MACROS ************************/

/*
 * Constants fof WE-9->15
 */
#define IW15_MAX_FREQUENCIES	16
#define IW15_MAX_BITRATES	8
#define IW15_MAX_TXPOWER	8
#define IW15_MAX_ENCODING_SIZES	8
#define IW15_MAX_SPY		8
#define IW15_MAX_AP		8

/****************************** TYPES ******************************/

/*
 *	Struct iw_range up to WE-15
 */
struct	iw15_range
{
	__u32		throughput;
	__u32		min_nwid;
	__u32		max_nwid;
	__u16		num_channels;
	__u8		num_frequency;
	struct iw_freq	freq[IW15_MAX_FREQUENCIES];
	__s32		sensitivity;
	struct iw_quality	max_qual;
	__u8		num_bitrates;
	__s32		bitrate[IW15_MAX_BITRATES];
	__s32		min_rts;
	__s32		max_rts;
	__s32		min_frag;
	__s32		max_frag;
	__s32		min_pmp;
	__s32		max_pmp;
	__s32		min_pmt;
	__s32		max_pmt;
	__u16		pmp_flags;
	__u16		pmt_flags;
	__u16		pm_capa;
	__u16		encoding_size[IW15_MAX_ENCODING_SIZES];
	__u8		num_encoding_sizes;
	__u8		max_encoding_tokens;
	__u16		txpower_capa;
	__u8		num_txpower;
	__s32		txpower[IW15_MAX_TXPOWER];
	__u8		we_version_compiled;
	__u8		we_version_source;
	__u16		retry_capa;
	__u16		retry_flags;
	__u16		r_time_flags;
	__s32		min_retry;
	__s32		max_retry;
	__s32		min_r_time;
	__s32		max_r_time;
	struct iw_quality	avg_qual;
};

/*
 * Union for all the versions of iwrange.
 * Fortunately, I mostly only add fields at the end, and big-bang
 * reorganisations are few.
 */
union	iw_range_raw
{
	struct iw15_range	range15;	/* WE 9->15 */
	struct iw_range		range;		/* WE 16->current */
};

/*
 * Offsets in iw_range struct
 */
#define iwr15_off(f)	( ((char *) &(((struct iw15_range *) NULL)->f)) - \
			  (char *) NULL)
#define iwr_off(f)	( ((char *) &(((struct iw_range *) NULL)->f)) - \
			  (char *) NULL)

/* Disable runtime version warning in ralink_get_range_info() */
int	iw_ignore_version_sp = 0;

/*------------------------------------------------------------------*/
/*
 * Get the range information out of the driver
 */
int
ralink_get_range_info(iwrange *	range, char* buffer, int length)
{
  union iw_range_raw *	range_raw;

  /* Point to the buffer */
  range_raw = (union iw_range_raw *) buffer;

  /* For new versions, we can check the version directly, for old versions
   * we use magic. 300 bytes is a also magic number, don't touch... */
  if (length < 300)
    {
      /* That's v10 or earlier. Ouch ! Let's make a guess...*/
      range_raw->range.we_version_compiled = 9;
    }

  /* Check how it needs to be processed */
  if (range_raw->range.we_version_compiled > 15)
    {
      /* This is our native format, that's easy... */
      /* Copy stuff at the right place, ignore extra */
      memcpy((char *) range, buffer, sizeof(iwrange));
    }
  else
    {
      /* Zero unknown fields */
      bzero((char *) range, sizeof(struct iw_range));

      /* Initial part unmoved */
      memcpy((char *) range,
	     buffer,
	     iwr15_off(num_channels));
      /* Frequencies pushed futher down towards the end */
      memcpy((char *) range + iwr_off(num_channels),
	     buffer + iwr15_off(num_channels),
	     iwr15_off(sensitivity) - iwr15_off(num_channels));
      /* This one moved up */
      memcpy((char *) range + iwr_off(sensitivity),
	     buffer + iwr15_off(sensitivity),
	     iwr15_off(num_bitrates) - iwr15_off(sensitivity));
      /* This one goes after avg_qual */
      memcpy((char *) range + iwr_off(num_bitrates),
	     buffer + iwr15_off(num_bitrates),
	     iwr15_off(min_rts) - iwr15_off(num_bitrates));
      /* Number of bitrates has changed, put it after */
      memcpy((char *) range + iwr_off(min_rts),
	     buffer + iwr15_off(min_rts),
	     iwr15_off(txpower_capa) - iwr15_off(min_rts));
      /* Added encoding_login_index, put it after */
      memcpy((char *) range + iwr_off(txpower_capa),
	     buffer + iwr15_off(txpower_capa),
	     iwr15_off(txpower) - iwr15_off(txpower_capa));
      /* Hum... That's an unexpected glitch. Bummer. */
      memcpy((char *) range + iwr_off(txpower),
	     buffer + iwr15_off(txpower),
	     iwr15_off(avg_qual) - iwr15_off(txpower));
      /* Avg qual moved up next to max_qual */
      memcpy((char *) range + iwr_off(avg_qual),
	     buffer + iwr15_off(avg_qual),
	     sizeof(struct iw_quality));
    }

  /* We are now checking much less than we used to do, because we can
   * accomodate more WE version. But, there are still cases where things
   * will break... */
  if (!iw_ignore_version_sp)
    {
      /* We don't like very old version (unfortunately kernel 2.2.X) */
      if (range->we_version_compiled <= 10)
	{
	  fprintf(stderr, "Warning: Driver for device %s has been compiled with an ancient version\n", "raxx");
	  fprintf(stderr, "of Wireless Extension, while this program support version 11 and later.\n");
	  fprintf(stderr, "Some things may be broken...\n\n");
	}

      /* We don't like future versions of WE, because we can't cope with
       * the unknown */
      if (range->we_version_compiled > WE_MAX_VERSION)
	{
	  fprintf(stderr, "Warning: Driver for device %s has been compiled with version %d\n", "raxx", range->we_version_compiled);
	  fprintf(stderr, "of Wireless Extension, while this program supports up to version %d.\n", WE_VERSION);
	  fprintf(stderr, "Some things may be broken...\n\n");
	}

      /* Driver version verification */
      if ((range->we_version_compiled > 10) &&
	 (range->we_version_compiled < range->we_version_source))
	{
	  fprintf(stderr, "Warning: Driver for device %s recommend version %d of Wireless Extension,\n", "raxx", range->we_version_source);
	  fprintf(stderr, "but has been compiled with version %d, therefore some driver features\n", range->we_version_compiled);
	  fprintf(stderr, "may not be available...\n\n");
	}
      /* Note : we are only trying to catch compile difference, not source.
       * If the driver source has not been updated to the latest, it doesn't
       * matter because the new fields are set to zero */
    }

  /* Don't complain twice.
   * In theory, the test apply to each individual driver, but usually
   * all drivers are compiled from the same kernel. */
  iw_ignore_version_sp = 1;

  return (0);
}

#define RTPRIV_IOCTL_SHOW			(SIOCIWFIRSTPRIV + 0x11)
#define RTPRIV_IOCTL_GET_MAC_TABLE		(SIOCIWFIRSTPRIV + 0x0F)
#define RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT	(SIOCIWFIRSTPRIV + 0x1F)

int
wl_ioctl(const char *ifname, int cmd, struct iwreq *pwrq)
{
	int ret = 0;
 	int s;

	/* open socket to kernel */
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0) {
		perror("socket");
		return errno;
	}

	/* do it */
	strncpy(pwrq->ifr_name, ifname, IFNAMSIZ);
	if ((ret = ioctl(s, cmd, pwrq)) < 0)
		perror(pwrq->ifr_name);

	/* cleanup */
	close(s);
	return ret;
}

char* GetBW(int BW)
{
	switch(BW)
	{
	case BW_10:
		return "10M";
	case BW_20:
		return "20M";
	case BW_40:
		return "40M";
	case BW_80:
		return "80M";
	case BW_160:
		return "160M";
	default:
		return "N/A";
	}
}

char* GetPhyMode(int Mode)
{
	switch(Mode)
	{
	case MODE_CCK:
		return "CCK";
	case MODE_OFDM:
		return "OFDM";
	case MODE_HTMIX:
		return "HTMIX";
	case MODE_HTGREENFIELD:
		return "HT_GF";
	case MODE_VHT:
		return "VHT";
	case MODE_HE:
	case MODE_HE_SU:
	case MODE_HE_24G:
	case MODE_HE_5G:
	case MODE_HE_EXT_SU:
	case MODE_HE_TRIG:
	case MODE_HE_MU:
		return "HE";
	default:
		return "N/A";
	}
}

static int
getMCS(MACHTTRANSMIT_SETTING HTSetting)
{
	int mcs_1ss = (int)HTSetting.field.MCS;

	if (HTSetting.field.MODE >= MODE_VHT) {
		if (mcs_1ss > 9)
			mcs_1ss %= 16;
	}

	return mcs_1ss;
}

static const int
MCSMappingRateTable[] =
{
	/* CCK */
	1, 2, 5, 11,

	/* OFDM */
	6, 9, 12, 18, 24, 36, 48, 54,

	/* 11n 20MHz, 800ns GI */
	6,  13, 19,  26,  39,  52,  58, 65,			/* 1ss , MCS 0-7 */
	13, 26, 39,  52,  78, 104, 117, 130,		/* 2ss , MCS 8-15 */
	19, 39, 58,  78, 117, 156, 175, 195,		/* 3ss , MCS 16-23 */
	26, 52, 78, 104, 156, 208, 234, 260,		/* 4ss , MCS 24-31 */

	/* 11n 40MHz, 800ns GI */
	13,  27,  40,  54,  81, 108, 121, 135,
	27,  54,  81, 108, 162, 216, 243, 270,
	40,  81, 121, 162, 243, 324, 364, 405,
	54, 108, 162, 216, 324, 432, 486, 540,

	/* 11n 20MHz, 400ns GI */
	7,  14, 21,  28,  43,  57,  65,  72,
	14, 28, 43,  57,  86, 115, 130, 144,
	21, 43, 65,  86, 130, 173, 195, 216,
	28, 57, 86, 115, 173, 231, 260, 288,

	/* 11n 40MHz, 400ns GI */
	15,  30,  45,  60,  90, 120, 135, 150,
	30,  60,  90, 120, 180, 240, 270, 300,
	45,  90, 135, 180, 270, 360, 405, 450,
	60, 120, 180, 240, 360, 480, 540, 600,

	/* 11ac 20 Mhz 800ns GI */
	6,  13, 19, 26,  39,  52,  58,  65,  78,  87,     /*1ss mcs 0~8*/
	13, 26, 39, 52,  78,  104, 117, 130, 156, 173,     /*2ss mcs 0~8*/
	19, 39, 58, 78,  117, 156, 175, 195, 234, 260,   /*3ss mcs 0~9*/
	26, 52, 78, 104, 156, 208, 234, 260, 312, 0,     /*4ss mcs 0~8*/

	/* 11ac 40 Mhz 800ns GI */
	13,	27,	40,	54,	 81,  108, 121, 135, 162, 180,   /*1ss mcs 0~9*/
	27,	54,	81,	108, 162, 216, 243, 270, 324, 360,   /*2ss mcs 0~9*/
	40,	81,	121, 162, 243, 324, 364, 405, 486, 540,  /*3ss mcs 0~9*/
	54,	108, 162, 216, 324, 432, 486, 540, 648, 720, /*4ss mcs 0~9*/

	/* 11ac 80 Mhz 800ns GI */
	29,	58,	87,	117, 175, 234, 263, 292, 351, 390,   /*1ss mcs 0~9*/
	58,	117, 175, 243, 351, 468, 526, 585, 702, 780, /*2ss mcs 0~9*/
	87,	175, 263, 351, 526, 702, 0,	877, 1053, 1170, /*3ss mcs 0~9*/
	117, 234, 351, 468, 702, 936, 1053, 1170, 1404, 1560, /*4ss mcs 0~9*/

	/* 11ac 160 Mhz 800ns GI */
	58,	117, 175, 234, 351, 468, 526, 585, 702, 780, /*1ss mcs 0~9*/
	117, 234, 351, 468, 702, 936, 1053, 1170, 1404, 1560, /*2ss mcs 0~9*/
	175, 351, 526, 702, 1053, 1404, 1579, 1755, 2160, 0, /*3ss mcs 0~8*/
	234, 468, 702, 936, 1404, 1872, 2106, 2340, 2808, 3120, /*4ss mcs 0~9*/

	/* 11ac 20 Mhz 400ns GI */
	7,	14,	21,	28,  43,  57,   65,	 72,  86,  96,    /*1ss mcs 0~8*/
	14,	28,	43,	57,	 86,  115,  130, 144, 173, 192,    /*2ss mcs 0~8*/
	21,	43,	65,	86,	 130, 173,  195, 216, 260, 288,  /*3ss mcs 0~9*/
	28,	57,	86,	115, 173, 231,  260, 288, 346, 0,    /*4ss mcs 0~8*/

	/* 11ac 40 Mhz 400ns GI */
	15,	30,	45,	60,	 90,  120,  135, 150, 180, 200,  /*1ss mcs 0~9*/
	30,	60,	90,	120, 180, 240,  270, 300, 360, 400,  /*2ss mcs 0~9*/
	45,	90,	135, 180, 270, 360,  405, 450, 540, 600, /*3ss mcs 0~9*/
	60,	120, 180, 240, 360, 480,  540, 600, 720, 800, /*4ss mcs 0~9*/

	/* 11ac 80 Mhz 400ns GI */
	32,	65,	97,	130, 195, 260,  292, 325, 390, 433,  /*1ss mcs 0~9*/
	65,	130, 195, 260, 390, 520,  585, 650, 780, 866, /*2ss mcs 0~9*/
	97,	195, 292, 390, 585, 780,  0, 975, 1170, 1300, /*3ss mcs 0~9*/
	130, 260, 390, 520, 780, 1040,	1170, 1300, 1560, 1733, /*4ss mcs 0~9*/

	/* 11ac 160 Mhz 400ns GI */
	65,	130, 195, 260, 390, 520,  585, 650, 780, 866, /*1ss mcs 0~9*/
	130, 260, 390, 520, 780, 1040,	1170, 1300, 1560, 1733, /*2ss mcs 0~9*/
	195, 390, 585, 780, 1170, 1560,	1755, 1950, 2340, 0, /*3ss mcs 0~8*/
	260, 520, 780, 1040, 1560, 2080, 2340, 2600, 3120, 3466, /*4ss mcs 0~9*/
};

#define MAX_NUM_HE_BANDWIDTHS 4
#define MAX_NUM_HE_SPATIAL_STREAMS 4
#define MAX_NUM_HE_MCS_ENTRIES 12
static const int he_mcs_phyrate_mapping_table[MAX_NUM_HE_BANDWIDTHS][MAX_NUM_HE_SPATIAL_STREAMS][MAX_NUM_HE_MCS_ENTRIES] = 
{
	{ /* 20 Mhz*/
		{  8, 17,  25,  34,  51,  68,  77,  86, 103, 114, 129, 143 },		/* 1 SS */
		{ 17, 34,  51,  68, 103, 137, 154, 172, 206, 229, 258, 286 },		/* 2 SS */
		{ 25, 51,  77, 103, 154, 206, 232, 258, 309, 344, 387, 430 },		/* 3 SS */
		{ 34, 68, 103, 137, 206, 275, 309, 344, 412, 458, 516, 573 }		/* 4 SS */
	},
	{ /* 40 Mhz*/
		{ 17,  34,  51,  68, 103, 137, 154, 172, 206, 229,  258, 286 },
		{ 34,  68, 103, 137, 206, 275, 309, 344, 412, 458,  516, 573 },
		{ 51, 103, 154, 206, 309, 412, 464, 516, 619, 688,  774, 860 },
		{ 68, 137, 206, 275, 412, 550, 619, 688, 825, 917, 1032, 1147 }
	},
	{ /* 80 Mhz*/
		{  36,  72, 108, 144, 216,  288,  324,  360,  432,  480,  540, 600 },
		{  72, 144, 216, 288, 432,  576,  648,  720,  864,  960, 1080, 1201 },
		{ 108, 216, 324, 432, 648,  864,  972, 1080, 1297, 1441, 1621, 1801 },
		{ 144, 288, 432, 576, 864, 1152, 1297, 1141, 1729, 1921, 2161, 2401 }
	},
	{ /* 160 Mhz*/
		{ 72,  144, 216,  288,  432,  576,  648,  720,  864,  960, 1080, 1201 },
		{ 144, 288, 432,  576,  864, 1152, 1297, 1441, 1729, 1921, 2161, 2401 },
		{ 216, 432, 648,  864, 1297, 1729, 1945, 2161, 2594, 2882, 3242, 3602 },
		{ 288, 576, 864, 1152, 1729, 2305, 2594, 2882, 3458, 3843, 4323, 4803 },
	}
};

static int getLegacyOFDMMCSIndex(unsigned char MCS)
{
	int mcs_index = MCS;
	if (MCS == 0xb)
		mcs_index = 0;
	else if (MCS == 0xf)
		mcs_index = 1;
	else if (MCS == 0xa)
		mcs_index = 2;
	else if (MCS == 0xe)
		mcs_index = 3;
	else if (MCS == 0x9)
		mcs_index = 4;
	else if (MCS == 0xd)
		mcs_index = 5;
	else if (MCS == 0x8)
		mcs_index = 6;
	else if (MCS == 0xc)
		mcs_index = 7;

	return mcs_index;
}

static int
getRate(MACHTTRANSMIT_SETTING HTSetting)
{
	int rate_count = sizeof(MCSMappingRateTable)/sizeof(int);
	int rate_index = 0;
	int mcs_1ss = 0;
	int num_ss_vht = 0;
	int bw = 0;

	if (HTSetting.field.MODE >= MODE_HE) {
		mcs_1ss = (unsigned char)HTSetting.field.MCS & 0xf;
		num_ss_vht = ((unsigned char)HTSetting.field.MCS >> 4) + 1;
		bw = (unsigned char)HTSetting.field.BW;

		if (bw > MAX_NUM_HE_BANDWIDTHS)
			bw = MAX_NUM_HE_BANDWIDTHS - 1;

		if (mcs_1ss > MAX_NUM_HE_MCS_ENTRIES)
			mcs_1ss = MAX_NUM_HE_MCS_ENTRIES - 1;
		
		if (num_ss_vht > MAX_NUM_HE_SPATIAL_STREAMS)
			num_ss_vht = MAX_NUM_HE_SPATIAL_STREAMS;

		return he_mcs_phyrate_mapping_table[bw][num_ss_vht-1][mcs_1ss];
	}
	
	if (HTSetting.field.MODE >= MODE_VHT) {
		mcs_1ss = (unsigned char)HTSetting.field.MCS & 0xf;
		num_ss_vht = ((unsigned char)HTSetting.field.MCS >> 4) + 1;

		if (HTSetting.field.BW == BW_20)
			rate_index = 140 + ((unsigned char)HTSetting.field.ShortGI * 160) + ((num_ss_vht - 1) * 10) + mcs_1ss;
		else if (HTSetting.field.BW == BW_40)
			rate_index = 180 + ((unsigned char)HTSetting.field.ShortGI * 160) + ((num_ss_vht - 1) * 10) + mcs_1ss;
		else if (HTSetting.field.BW == BW_80)
			rate_index = 220 + ((unsigned char)HTSetting.field.ShortGI * 160) + ((num_ss_vht - 1) * 10) + mcs_1ss;
		else if (HTSetting.field.BW == BW_160)
			rate_index = 260 + ((unsigned char)HTSetting.field.ShortGI * 160) + ((num_ss_vht - 1) * 10) + mcs_1ss;
	}
	else if (HTSetting.field.MODE >= MODE_HTMIX)
		rate_index = 12 + ((unsigned char)HTSetting.field.BW * 32) + ((unsigned char)HTSetting.field.ShortGI * 64) + ((unsigned char)HTSetting.field.MCS);
	else if (HTSetting.field.MODE == MODE_OFDM)
		rate_index = getLegacyOFDMMCSIndex((unsigned char)(HTSetting.field.MCS)) + 4;
	else if (HTSetting.field.MODE == MODE_CCK)
		rate_index = (unsigned char)(HTSetting.field.MCS);

	if (rate_index < 0)
		rate_index = 0;

	if (rate_index >= rate_count)
		rate_index = rate_count-1;

	return (MCSMappingRateTable[rate_index]);
}

int
get_apcli_peer_connected(const char *ifname, struct iwreq *p_wrq)
{
	if (wl_ioctl(ifname, SIOCGIWAP, p_wrq) >= 0) {
		p_wrq->u.ap_addr.sa_family = ARPHRD_ETHER;
		if (p_wrq->u.ap_addr.sa_data[0] ||
		    p_wrq->u.ap_addr.sa_data[1] ||
		    p_wrq->u.ap_addr.sa_data[2] ||
		    p_wrq->u.ap_addr.sa_data[3] ||
		    p_wrq->u.ap_addr.sa_data[4] ||
		    p_wrq->u.ap_addr.sa_data[5] ) {
			return 1;
		}
	}

	return 0;
}

int
get_apcli_wds_entry(const char *ifname, RT_802_11_MAC_ENTRY *pme)
{
	struct iwreq wrq;

	bzero(pme, sizeof(RT_802_11_MAC_ENTRY));
	wrq.u.data.pointer = pme;
	wrq.u.data.length = sizeof(RT_802_11_MAC_ENTRY);
	wrq.u.data.flags = 0;

	if (wl_ioctl(ifname, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) >= 0 &&
	    wrq.u.data.length == sizeof(RT_802_11_MAC_ENTRY)) {
		return 1;
	}

	return 0;
}

int
is_mac_in_sta_list(const unsigned char* p_mac)
{
	int i;
	struct iwreq wrq;
	char mac_table_data[4096];

#if BOARD_HAS_5G_RADIO
	/* query wl for authenticated sta list */
	memset(mac_table_data, 0, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(IFNAME_5G_MAIN, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) >= 0) {
		RT_802_11_MAC_TABLE *mp = (RT_802_11_MAC_TABLE *)wrq.u.data.pointer;
		for (i = 0; i < mp->Num; i++) {
			if (memcmp(mp->Entry[i].Addr, p_mac, ETHER_ADDR_LEN) == 0)
#if defined (BOARD_MT7915_DBDC)
				return (mp->Entry[i].ApIdx == 2) ? 3 : 4;
#else
				return (mp->Entry[i].ApIdx == 0) ? 3 : 4;
#endif
		}
	}
#endif

#if defined(USE_RT3352_MII)
	if (nvram_get_int("inic_disable") == 1)
		return 0;

	if (nvram_get_int("mlme_radio_rt") == 0)
		return 0;

	/* query rt for authenticated sta list */
	memset(mac_table_data, 0, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(IFNAME_2G_MAIN, RTPRIV_IOCTL_GET_MAC_TABLE, &wrq) >= 0) {
		RT_802_11_MAC_TABLE_INIC *mp = (RT_802_11_MAC_TABLE_INIC *)wrq.u.data.pointer;
		for (i = 0; i < mp->Num; i++) {
			if (memcmp(mp->Entry[i].Addr, p_mac, ETHER_ADDR_LEN) == 0)
				return (mp->Entry[i].ApIdx == 0) ? 1 : 2;
		}
	}
#else
	/* query rt for authenticated sta list */
	memset(mac_table_data, 0, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(IFNAME_2G_MAIN, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) >= 0) {
		RT_802_11_MAC_TABLE *mp = (RT_802_11_MAC_TABLE *)wrq.u.data.pointer;
		for (i = 0; i < mp->Num; i++) {
			if (memcmp(mp->Entry[i].Addr, p_mac, ETHER_ADDR_LEN) == 0)
#if defined (BOARD_MT7615_DBDC)
				return (mp->Entry[i].ApIdx == 2) ? 1 : 2;
#else
				return (mp->Entry[i].ApIdx == 0) ? 1 : 2;
#endif
		}
	}
#endif

	return 0;
}

static int
print_apcli_wds_header(webs_t wp, const char *caption)
{
	int ret = 0;

	ret += websWrite(wp, caption);
	ret += websWrite(wp, "----------------------------------------\n");
	ret += websWrite(wp, "%-19s%-8s%-4s%-4s%-4s%-5s%-5s%-6s%-5s\n",
				   "BSSID", "PhyMode", "BW", "MCS", "SGI", "LDPC", "STBC", "TRate", "RSSI");

	return ret;
}

static int
get_rssi_from_me(RT_802_11_MAC_ENTRY *me, int num_ss_rx)
{
	int rssi;

	rssi = -127;
	if ((int)me->AvgRssi0 > rssi && me->AvgRssi0 != 0)
		rssi = (int)me->AvgRssi0;
	if (num_ss_rx > 1) {
		if ((int)me->AvgRssi1 > rssi && me->AvgRssi1 != 0)
			rssi = (int)me->AvgRssi1;
	}
	if (num_ss_rx > 2) {
		if ((int)me->AvgRssi2 > rssi && me->AvgRssi2 != 0)
			rssi = (int)me->AvgRssi2;
	}
	return rssi;
}

static int
print_apcli_wds_entry(webs_t wp, RT_802_11_MAC_ENTRY *me, int num_ss_rx)
{
	int ret, rssi;

	ret = 0;

	rssi = -127;
	if ((int)me->AvgRssi0 > rssi && me->AvgRssi0 != 0)
		rssi = (int)me->AvgRssi0;
	if (num_ss_rx > 1) {
		if ((int)me->AvgRssi1 > rssi && me->AvgRssi1 != 0)
			rssi = (int)me->AvgRssi1;
	}
	if (num_ss_rx > 2) {
		if ((int)me->AvgRssi2 > rssi && me->AvgRssi2 != 0)
			rssi = (int)me->AvgRssi2;
	}

	ret += websWrite(wp, "%02X:%02X:%02X:%02X:%02X:%02X  %-7s %3s %3d %3s %4s %4s %4dM %4d\n",
			me->Addr[0], me->Addr[1], me->Addr[2],
			me->Addr[3], me->Addr[4], me->Addr[5],
			GetPhyMode(me->TxRate.field.MODE),
			GetBW(me->TxRate.field.BW),
			getMCS(me->TxRate),
			me->TxRate.field.ShortGI ? "YES" : "NO",
			me->TxRate.field.ldpc ? "YES" : "NO",
			me->TxRate.field.STBC ? "YES" : "NO",
			getRate(me->TxRate),
			rssi
		);

	return ret;
}

static int
print_sta_list(webs_t wp, RT_802_11_MAC_TABLE *mp, int num_ss_rx, int ap_idx)
{
	int ret, i, hr, min, sec, rssi;

	ret = 0;

#if defined (BOARD_MT7615_DBDC) || (BOARD_MT7915_DBDC)
	ret += websWrite(wp, "\nAP %s Stations List\n", (ap_idx == 0 || ap_idx == 2) ? "Main" : "Guest");
#else
	ret += websWrite(wp, "\nAP %s Stations List\n", (ap_idx == 0) ? "Main" : "Guest");
#endif
	ret += websWrite(wp, "----------------------------------------\n");
	ret += websWrite(wp, "%-19s%-8s%-4s%-4s%-4s%-5s%-5s%-7s%-7s%-5s%-4s%-12s\n",
			   "MAC", "PhyMode", "BW", "MCS", "SGI", "LDPC", "STBC", "TxRate", "RxRate", "RSSI", "PSM", "ConnectTime");

	for (i = 0; i < mp->Num; i++) {
		if ((int)mp->Entry[i].ApIdx != ap_idx)
			continue;

		hr = mp->Entry[i].ConnectedTime / 3600;
		min = (mp->Entry[i].ConnectedTime % 3600) / 60;
		sec = mp->Entry[i].ConnectedTime - hr * 3600 - min * 60;
		rssi = -127;
		if ((int)mp->Entry[i].AvgRssi0 > rssi && mp->Entry[i].AvgRssi0 != 0)
			rssi = (int)mp->Entry[i].AvgRssi0;
		if (num_ss_rx > 1) {
			if ((int)mp->Entry[i].AvgRssi1 > rssi && mp->Entry[i].AvgRssi1 != 0)
				rssi = (int)mp->Entry[i].AvgRssi1;
		}
		if (num_ss_rx > 2) {
			if ((int)mp->Entry[i].AvgRssi2 > rssi && mp->Entry[i].AvgRssi2 != 0)
				rssi = (int)mp->Entry[i].AvgRssi2;
		}

		MACHTTRANSMIT_SETTING RxRate;
		bzero(&RxRate, sizeof(RxRate));
		RxRate.word = mp->Entry[i].LastRxRate;

		ret += websWrite(wp, "%02X:%02X:%02X:%02X:%02X:%02X  %-7s %3s %3d %3s %4s %4s %5dM %5dM %4d %3s %02d:%02d:%02d\n",
				mp->Entry[i].Addr[0], mp->Entry[i].Addr[1], mp->Entry[i].Addr[2],
				mp->Entry[i].Addr[3], mp->Entry[i].Addr[4], mp->Entry[i].Addr[5],
				GetPhyMode(mp->Entry[i].TxRate.field.MODE),
				GetBW(mp->Entry[i].TxRate.field.BW),
				getMCS(mp->Entry[i].TxRate),
				mp->Entry[i].TxRate.field.ShortGI ? "YES" : "NO",
				mp->Entry[i].TxRate.field.ldpc ? "YES" : "NO",
				mp->Entry[i].TxRate.field.STBC ? "YES" : "NO",
				getRate(mp->Entry[i].TxRate), getRate(RxRate),
				rssi,
				mp->Entry[i].Psm ? "YES" : "NO",
				hr, min, sec
			);
	}

	return ret;
}

#if defined(USE_RT3352_MII)
static int
getRate_inic(MACHTTRANSMIT_SETTING_INIC HTSetting)
{
	int rate_count = sizeof(MCSMappingRateTable)/sizeof(int);
	int rate_index = 0;

	if (HTSetting.field.MODE >= MODE_HTMIX)
		rate_index = 12 + ((unsigned char)HTSetting.field.BW * 24) + ((unsigned char)HTSetting.field.ShortGI * 48) + ((unsigned char)HTSetting.field.MCS);
	else if (HTSetting.field.MODE == MODE_OFDM)
		rate_index = (unsigned char)(HTSetting.field.MCS) + 4;
	else if (HTSetting.field.MODE == MODE_CCK)
		rate_index = (unsigned char)(HTSetting.field.MCS);

	if (rate_index < 0)
		rate_index = 0;

	if (rate_index >= rate_count)
		rate_index = rate_count-1;

	return (MCSMappingRateTable[rate_index] * 5)/10;
}

static int
print_sta_list_inic(webs_t wp, RT_802_11_MAC_TABLE_INIC* mp, int num_ss_rx, int ap_idx)
{
	int ret, i, hr, min, sec, rssi;

	ret = 0;

	ret += websWrite(wp, "\nAP %s Stations List\n", (ap_idx == 0) ? "Main" : "Guest");
	ret += websWrite(wp, "----------------------------------------\n");
	ret += websWrite(wp, "%-19s%-8s%-4s%-4s%-4s%-5s%-5s%-6s%-5s%-4s%-12s\n",
			   "MAC", "PhyMode", "BW", "MCS", "SGI", "LDPC", "STBC", "TRate", "RSSI", "PSM", "ConnectTime");

	for (i = 0; i < mp->Num; i++) {
		if ((int)mp->Entry[i].ApIdx != ap_idx)
			continue;

		hr = mp->Entry[i].ConnectedTime / 3600;
		min = (mp->Entry[i].ConnectedTime % 3600) / 60;
		sec = mp->Entry[i].ConnectedTime - hr * 3600 - min * 60;
		rssi = -127;
		if ((int)mp->Entry[i].AvgRssi0 > rssi && mp->Entry[i].AvgRssi0 != 0)
			rssi = (int)mp->Entry[i].AvgRssi0;
		if (num_ss_rx > 1) {
			if ((int)mp->Entry[i].AvgRssi1 > rssi && mp->Entry[i].AvgRssi1 != 0)
				rssi = (int)mp->Entry[i].AvgRssi1;
		}

		ret += websWrite(wp, "%02X:%02X:%02X:%02X:%02X:%02X  %-7s %3s %3d %3s %4s %4s %4dM %4d %3s %02d:%02d:%02d\n",
				mp->Entry[i].Addr[0], mp->Entry[i].Addr[1], mp->Entry[i].Addr[2],
				mp->Entry[i].Addr[3], mp->Entry[i].Addr[4], mp->Entry[i].Addr[5],
				GetPhyMode(mp->Entry[i].TxRate.field.MODE),
				GetBW(mp->Entry[i].TxRate.field.BW),
				mp->Entry[i].TxRate.field.MCS,
				mp->Entry[i].TxRate.field.ShortGI ? "YES" : "NO",
				"NO",
				mp->Entry[i].TxRate.field.STBC ? "YES" : "NO",
				getRate_inic(mp->Entry[i].TxRate),
				rssi,
				mp->Entry[i].Psm ? "YES" : "NO",
				hr, min, sec
			);
	}

	return ret;
}

static int
print_mac_table_inic(webs_t wp, const char *wif_name, int num_ss_rx, int is_guest_on)
{
	char mac_table_data[4096];
	struct iwreq wrq;
	RT_802_11_MAC_TABLE_INIC *mp;
	int ret = 0;

	bzero(mac_table_data, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;

	if (wl_ioctl(wif_name, RTPRIV_IOCTL_GET_MAC_TABLE, &wrq) >= 0) {
		mp = (RT_802_11_MAC_TABLE_INIC*)wrq.u.data.pointer;

		ret += print_sta_list_inic(wp, mp, num_ss_rx, 0);
		if (is_guest_on)
			ret += print_sta_list_inic(wp, mp, num_ss_rx, 1);
	}

	return ret;
}
#endif

static int
print_wmode(webs_t wp, unsigned int wmode, unsigned int phy_mode)
{
	char buf[32] = {0};
	int ret = 0;

	if (wmode) {
		char *p = buf;
		if (wmode & WMODE_A)
			p += sprintf(p, "/a");
		if (wmode & WMODE_B)
			p += sprintf(p, "/b");
		if (wmode & WMODE_G)
			p += sprintf(p, "/g");
		if (wmode & WMODE_GN)
			p += sprintf(p, "/n");
		if (wmode & WMODE_AN)
			p += sprintf(p, "/n");
		if (wmode & WMODE_AC)
			p += sprintf(p, "/ac");
		if ((wmode & WMODE_AX_24G) || (wmode & WMODE_AX_5G) || (wmode & WMODE_AX_6G))
			p += sprintf(p, "/ax");
		if (p != buf)
			ret += websWrite(wp, "WPHY Mode\t: 11%s\n", buf+1);
	} else {
		switch (phy_mode)
		{
		case PHY_11BG_MIXED:
			strcpy(buf, "b/g");
			break;
		case PHY_11B:
			strcpy(buf, "b");
			break;
		case PHY_11A:
			strcpy(buf, "a");
			break;
		case PHY_11ABG_MIXED:
			strcpy(buf, "a/b/g");
			break;
		case PHY_11G:
			strcpy(buf, "g");
			break;
		case PHY_11ABGN_MIXED:
			strcpy(buf, "a/b/g/n");
			break;
		case PHY_11N:
		case PHY_11N_5G:
			strcpy(buf, "n");
			break;
		case PHY_11GN_MIXED:
			strcpy(buf, "g/n");
			break;
		case PHY_11AN_MIXED:
			strcpy(buf, "a/n");
			break;
		case PHY_11BGN_MIXED:
			strcpy(buf, "b/g/n");
			break;
		case PHY_11AGN_MIXED:
			strcpy(buf, "a/g/n");
			break;
		case PHY_11AX_24G:
			strcpy(buf, "b/g/n/ax");
			break;
		case PHY_11AX_5G:
			strcpy(buf, "a/n/ac/ax");
			break;
		case PHY_11AX_6G:
			strcpy(buf, "ax");
			break;
		case PHY_11AX_24G_6G:
			strcpy(buf, "g/n/ax");
			break;
		case PHY_11AX_5G_6G:
			strcpy(buf, "a/n/ac/ax");
			break;
		case PHY_11AX_24G_5G_6G:
			strcpy(buf, "a/b/g/n/ac/ax");
			break;
		}
		if (buf[0])
			ret += websWrite(wp, "WPHY Mode\t: 11%s\n", buf);
	}

	return ret;
}

static int
print_mac_table(webs_t wp, const char *wif_name, int num_ss_rx, int is_guest_on)
{
	char mac_table_data[4096];
	struct iwreq wrq;
	RT_802_11_MAC_TABLE *mp;
	int ret = 0;

#if defined (BOARD_MT7615_DBDC)
/*
	5g main ra0: apidx=0
	5g guest ra1: apidx=1
	2.4g main rax0: apidx=2
	2.4g guest rax1: apidx=3
*/
	int apidx = 0; //default: main 5g, ra0, apidx=0
	int apidx_guest = 1;//default: guest 5g, ra1, apidx=1
	if (!strcmp(wif_name, IFNAME_2G_MAIN)) {
		apidx = 2;
		apidx_guest = 3;
	}
#elif defined (BOARD_MT7915_DBDC)
	int apidx = 2;
	int apidx_guest = 3;
	if (!strcmp(wif_name, IFNAME_2G_MAIN)) {
		apidx = 0;
		apidx_guest = 1;
	}
#endif
	bzero(mac_table_data, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;

	if (wl_ioctl(wif_name, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) >= 0) {
		mp = (RT_802_11_MAC_TABLE*)wrq.u.data.pointer;
#if defined (BOARD_MT7615_DBDC) || defined (BOARD_MT7915_DBDC)
		ret += print_sta_list(wp, mp, num_ss_rx, apidx); 
#else
		ret += print_sta_list(wp, mp, num_ss_rx, 0);
#endif
		if (is_guest_on)
#if defined (BOARD_MT7615_DBDC) || defined (BOARD_MT7915_DBDC)
			ret += print_sta_list(wp, mp, num_ss_rx, apidx_guest);
#else
			ret += print_sta_list(wp, mp, num_ss_rx, 1);
#endif
	}

	return ret;
}

static int
print_radio_status(webs_t wp, int is_aband)
{
	int ret, i, channel, op_mode, ht_mode, is_guest_on, num_ss_rx;
	unsigned int wmode, phy_mode;
	const char *caption, *wif_ap[2], *wif_wds[4], *wif_apcli;
	struct iw_range range;
	double freq;
	char buffer[sizeof(iwrange) * 2];
	unsigned char mac[8];
	struct iwreq wrq0;
	struct iwreq wrq1;
	struct iwreq wrq2;

	ret = 0;

#if BOARD_HAS_5G_RADIO
	if (is_aband) {
		if (nvram_match("wl_radio_x", "0")
#if defined(USE_IWPRIV_RADIO_5G)
		 || nvram_match("mlme_radio_wl", "0")
#endif
		   ) {
			ret += websWrite(wp, "Radio %s is disabled\n", "5GHz");
			return ret;
		}
		
		wif_ap[0]  = IFNAME_5G_MAIN;
		wif_ap[1]  = IFNAME_5G_GUEST;
		wif_wds[0] = IFNAME_5G_WDS0;
		wif_wds[1] = IFNAME_5G_WDS1;
		wif_wds[2] = IFNAME_5G_WDS2;
		wif_wds[3] = IFNAME_5G_WDS3;
		wif_apcli  = IFNAME_5G_APCLI;
	} else
#endif
	{
		if (nvram_match("rt_radio_x", "0")
#if defined(USE_IWPRIV_RADIO_2G) || defined(USE_RT3352_MII)
		 || nvram_match("mlme_radio_rt", "0")
#endif
		   ) {
			ret += websWrite(wp, "Radio %s is disabled\n", "2.4GHz");
			return ret;
		}
		
		wif_ap[0]  = IFNAME_2G_MAIN;
		wif_ap[1]  = IFNAME_2G_GUEST;
		wif_wds[0] = IFNAME_2G_WDS0;
		wif_wds[1] = IFNAME_2G_WDS1;
		wif_wds[2] = IFNAME_2G_WDS2;
		wif_wds[3] = IFNAME_2G_WDS3;
		wif_apcli  = IFNAME_2G_APCLI;
	}

	op_mode = nvram_wlan_get_int(is_aband, "mode_x");
	ht_mode = nvram_wlan_get_int(is_aband, "gmode");
	num_ss_rx = nvram_wlan_get_int(is_aband, "stream_rx");
	is_guest_on = (nvram_wlan_get_int(is_aband, "guest_enable") == 1);

	caption = (op_mode == 1) ? "WDS" : "AP Main";

	if (op_mode != 3) {
		if (wl_ioctl(wif_ap[0], SIOCGIWAP, &wrq0) < 0) {
			ret += websWrite(wp, "Radio is disabled\n");
			return ret;
		}
		wrq0.u.ap_addr.sa_family = ARPHRD_ETHER;
		ret += websWrite(wp, "MAC (%s)\t: %02X:%02X:%02X:%02X:%02X:%02X\n", caption,
			(unsigned char)wrq0.u.ap_addr.sa_data[0],
			(unsigned char)wrq0.u.ap_addr.sa_data[1],
			(unsigned char)wrq0.u.ap_addr.sa_data[2],
			(unsigned char)wrq0.u.ap_addr.sa_data[3],
			(unsigned char)wrq0.u.ap_addr.sa_data[4],
			(unsigned char)wrq0.u.ap_addr.sa_data[5]);
	}

	if (op_mode != 1 && op_mode != 3 && is_guest_on) {
		if (wl_ioctl(wif_ap[1], SIOCGIWAP, &wrq0) >= 0) {
			wrq0.u.ap_addr.sa_family = ARPHRD_ETHER;
			ret += websWrite(wp, "MAC (%s)\t: %02X:%02X:%02X:%02X:%02X:%02X\n", "AP Guest",
				(unsigned char)wrq0.u.ap_addr.sa_data[0],
				(unsigned char)wrq0.u.ap_addr.sa_data[1],
				(unsigned char)wrq0.u.ap_addr.sa_data[2],
				(unsigned char)wrq0.u.ap_addr.sa_data[3],
				(unsigned char)wrq0.u.ap_addr.sa_data[4],
				(unsigned char)wrq0.u.ap_addr.sa_data[5]);
		}
	}

	if (op_mode == 3 || op_mode == 4) {
		if (get_interface_hwaddr(wif_apcli, mac) == 0) {
			ret += websWrite(wp, "MAC (%s)\t: %02X:%02X:%02X:%02X:%02X:%02X\n", "AP-Client",
				mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
		}
	}

	if (wl_ioctl(wif_ap[0], SIOCGIWFREQ, &wrq1) < 0)
		return ret;

	bzero(buffer, sizeof(buffer));
	wrq2.u.data.pointer = (caddr_t) buffer;
	wrq2.u.data.length = sizeof(buffer);
	wrq2.u.data.flags = 0;

	if (wl_ioctl(wif_ap[0], SIOCGIWRANGE, &wrq2) < 0)
		return ret;

	if (ralink_get_range_info(&range, buffer, wrq2.u.data.length) < 0)
		return ret;

	wmode = 0;
	phy_mode = 0;

	bzero(buffer, sizeof(unsigned long));
	wrq2.u.data.length = sizeof(unsigned long);
	wrq2.u.data.pointer = (caddr_t) buffer;
	wrq2.u.data.flags = RT_OID_802_11_PHY_MODE;

	if (wl_ioctl(wif_ap[0], RT_PRIV_IOCTL, &wrq2) < 0) {
		wrq2.u.data.flags = RT_OID_GET_PHY_MODE;
		if (wl_ioctl(wif_ap[0], RT_PRIV_IOCTL, &wrq2) < 0) {
			phy_mode = calc_phy_mode(ht_mode, is_aband);
		} else {
			if (wrq2.u.data.length == 1)
				memcpy(&phy_mode, wrq2.u.data.pointer, wrq2.u.data.length);
			else
				phy_mode = wrq2.u.mode;
		}
	} else {
		memcpy(&wmode, wrq2.u.data.pointer, wrq2.u.data.length);
	}

	freq = iw_freq2float(&(wrq1.u.freq));
	if (freq < KILO) {
		channel = (int) freq;
	} else {
		channel = iw_freq_to_channel(freq, &range);
		if (channel < 0)
			channel = 0;
	}

	caption = "Operation Mode";

	if (op_mode == 1)
		ret += websWrite(wp, "%s\t: WDS bridge\n", caption);
	else if (op_mode == 2)
		ret += websWrite(wp, "%s\t: WDS repeater (bridge + AP)\n", caption);
	else if (op_mode == 3)
		ret += websWrite(wp, "%s\t: AP-Client\n", caption);
	else if (op_mode == 4)
		ret += websWrite(wp, "%s\t: AP-Client + AP\n", caption);
	else
		ret += websWrite(wp, "%s\t: AP\n", caption);

	ret += print_wmode(wp, wmode, phy_mode);

	ret += websWrite(wp, "Channel Main\t: %d\n", channel);

	if (op_mode == 3 || op_mode == 4) {
		struct iwreq wrq;
		
		if (get_apcli_peer_connected(wif_apcli, &wrq)) {
#if defined(USE_RT3352_MII)
			if (!is_aband) {
				ret += websWrite(wp, "STA Connected\t: YES -> [%02X:%02X:%02X:%02X:%02X:%02X]\n",
					(unsigned char)wrq.u.ap_addr.sa_data[0],
					(unsigned char)wrq.u.ap_addr.sa_data[1],
					(unsigned char)wrq.u.ap_addr.sa_data[2],
					(unsigned char)wrq.u.ap_addr.sa_data[3],
					(unsigned char)wrq.u.ap_addr.sa_data[4],
					(unsigned char)wrq.u.ap_addr.sa_data[5]);
			} else
#endif
			{
				RT_802_11_MAC_ENTRY me;
				
				if (get_apcli_wds_entry(wif_apcli, &me)) {
					ret += print_apcli_wds_header(wp, "\nAP-Client Connection\n");
					ret += print_apcli_wds_entry(wp, &me, num_ss_rx);
				}
			}
		} else {
			ret += websWrite(wp, "STA Connected\t: %s\n", "NO");
		}
	}

	if ((op_mode == 1 || op_mode == 2)
#if defined(USE_RT3352_MII)
	    && (is_aband)
#endif
	    ) {
		RT_802_11_MAC_ENTRY me;
		
		ret += print_apcli_wds_header(wp, "\nWDS Peers\n");
		
		for (i = 0; i < 4; i++) {
			if (get_apcli_wds_entry(wif_wds[i], &me))
				ret += print_apcli_wds_entry(wp, &me, num_ss_rx);
		}
	}

	if (op_mode != 1 && op_mode != 3) {
#if defined(USE_RT3352_MII)
		if (!is_aband)
			ret += print_mac_table_inic(wp, wif_ap[0], num_ss_rx, is_guest_on);
		else
#endif
		ret += print_mac_table(wp, wif_ap[0], num_ss_rx, is_guest_on);
	}

	return ret;
}

#if BOARD_HAS_5G_RADIO
int
ej_wl_status_5g(int eid, webs_t wp, int argc, char **argv)
{
	return print_radio_status(wp, 1);
}
#endif

int
ej_wl_status_2g(int eid, webs_t wp, int argc, char **argv)
{
	return print_radio_status(wp, 0);
}

int 
ej_wl_auth_list(int eid, webs_t wp, int argc, char **argv)
{
	struct iwreq wrq;
	int i, firstRow = 1, ret = 0;
	char mac_table_data[4096];
	char mac[18];
	int num_ss_rx;

#if BOARD_HAS_5G_RADIO
	/* query wl for authenticated sta list */
	memset(mac_table_data, 0, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(IFNAME_5G_MAIN, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) >= 0)
	{
		RT_802_11_MAC_TABLE *mp = (RT_802_11_MAC_TABLE *)wrq.u.data.pointer;
		num_ss_rx = nvram_wlan_get_int(1, "stream_rx");
		for (i=0; i<mp->Num; i++)
		{
			sprintf(mac, "%02X:%02X:%02X:%02X:%02X:%02X",
				mp->Entry[i].Addr[0], mp->Entry[i].Addr[1],
				mp->Entry[i].Addr[2], mp->Entry[i].Addr[3],
				mp->Entry[i].Addr[4], mp->Entry[i].Addr[5]);
			
			if (firstRow)
				firstRow = 0;
			else
				ret+=websWrite(wp, ", ");
			
			ret+=websWrite(wp, "\"%s\":%d", mac, get_rssi_from_me(&mp->Entry[i], num_ss_rx));
		}
	}
#endif

	num_ss_rx = nvram_wlan_get_int(0, "stream_rx");

#if defined(USE_RT3352_MII)
	if (nvram_get_int("inic_disable") == 1)
		return ret;

	/* query rt for authenticated sta list */
	memset(mac_table_data, 0, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(IFNAME_2G_MAIN, RTPRIV_IOCTL_GET_MAC_TABLE, &wrq) >= 0)
	{
		RT_802_11_MAC_TABLE_INIC *mp = (RT_802_11_MAC_TABLE_INIC *)wrq.u.data.pointer;
		for (i = 0; i < mp->Num; i++)
		{
			sprintf(mac, "%02X:%02X:%02X:%02X:%02X:%02X",
				mp->Entry[i].Addr[0], mp->Entry[i].Addr[1],
				mp->Entry[i].Addr[2], mp->Entry[i].Addr[3],
				mp->Entry[i].Addr[4], mp->Entry[i].Addr[5]);
			
			if (firstRow)
				firstRow = 0;
			else
				ret+=websWrite(wp, ", ");
			
			ret+=websWrite(wp, "\"%s\":%d", mac, get_rssi_from_me(&mp->Entry[i], num_ss_rx));
		}
	}
#else
	/* query rt for authenticated sta list */
	memset(mac_table_data, 0, sizeof(mac_table_data));
	wrq.u.data.pointer = mac_table_data;
	wrq.u.data.length = sizeof(mac_table_data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(IFNAME_2G_MAIN, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) >= 0)
	{
		RT_802_11_MAC_TABLE *mp = (RT_802_11_MAC_TABLE *)wrq.u.data.pointer;
		for (i = 0; i < mp->Num; i++)
		{
			sprintf(mac, "%02X:%02X:%02X:%02X:%02X:%02X",
				mp->Entry[i].Addr[0], mp->Entry[i].Addr[1],
				mp->Entry[i].Addr[2], mp->Entry[i].Addr[3],
				mp->Entry[i].Addr[4], mp->Entry[i].Addr[5]);
			
			if (firstRow)
				firstRow = 0;
			else
				ret+=websWrite(wp, ", ");
			
			ret+=websWrite(wp, "\"%s\":%d", mac, get_rssi_from_me(&mp->Entry[i], num_ss_rx));
		}
	}
#endif

	return ret;
}

/*
 * padavan-tw：裝置頁用的 Wi-Fi 裝置明細（tw_status.asp 的 tw_wl2）
 *   "MAC":[頻段 2／5, 訊號 dBm, 下行 Mbps（路由器送給裝置）, 上行 Mbps, 這次已連線秒數, IoT 網路 0／1]
 * 速率是驅動的協商速率，換算跟 Wi-Fi 狀態頁（print_sta_list）同一套
 */
#if !defined(USE_RT3352_MII) || BOARD_HAS_5G_RADIO
static int
tw_wl_detail_table(webs_t wp, const char *ifname, int band, int num_ss_rx, int *first)
{
	char data[4096];
	struct iwreq wrq;
	RT_802_11_MAC_TABLE *mp;
	int i, ret = 0;

	memset(data, 0, sizeof(data));
	wrq.u.data.pointer = data;
	wrq.u.data.length = sizeof(data);
	wrq.u.data.flags = 0;
	if (wl_ioctl(ifname, RTPRIV_IOCTL_GET_MAC_TABLE_STRUCT, &wrq) < 0)
		return 0;
	mp = (RT_802_11_MAC_TABLE *)wrq.u.data.pointer;
	for (i = 0; i < mp->Num; i++) {
		RT_802_11_MAC_ENTRY *e = &mp->Entry[i];
		MACHTTRANSMIT_SETTING rx;
		int b = band, guest;

#if defined (BOARD_MT7915_DBDC)
		b = (e->ApIdx >= 2) ? 5 : 2;	/* 0／1＝2.4G 主／訪客，2／3＝5G（print_mac_table） */
		guest = e->ApIdx & 1;
#elif defined (BOARD_MT7615_DBDC)
		b = (e->ApIdx >= 2) ? 2 : 5;
		guest = e->ApIdx & 1;
#else
		guest = (e->ApIdx != 0);
#endif
		bzero(&rx, sizeof(rx));
		rx.word = e->LastRxRate;
		ret += websWrite(wp, "%s\"%02X:%02X:%02X:%02X:%02X:%02X\":[%d,%d,%d,%d,%u,%d]", *first ? "" : ",",
			e->Addr[0], e->Addr[1], e->Addr[2], e->Addr[3], e->Addr[4], e->Addr[5],
			b, get_rssi_from_me(e, num_ss_rx), getRate(e->TxRate), getRate(rx),
			(unsigned int)e->ConnectedTime, guest);
		*first = 0;
	}
	return ret;
}
#endif

int
ej_tw_wl_detail(int eid, webs_t wp, int argc, char **argv)
{
	int first = 1, ret = 0;

#if defined (BOARD_MT7615_DBDC) || defined (BOARD_MT7915_DBDC)
	/* 兩個頻段在同一張表 */
	ret += tw_wl_detail_table(wp, IFNAME_5G_MAIN, 5, nvram_wlan_get_int(1, "stream_rx"), &first);
#else
#if BOARD_HAS_5G_RADIO
	ret += tw_wl_detail_table(wp, IFNAME_5G_MAIN, 5, nvram_wlan_get_int(1, "stream_rx"), &first);
#endif
#if !defined(USE_RT3352_MII)
	ret += tw_wl_detail_table(wp, IFNAME_2G_MAIN, 2, nvram_wlan_get_int(0, "stream_rx"), &first);
#endif
#endif
	return ret;
}


/*
 * padavan-tw：鄰近 AP 掃描結果（驅動 GSITESURVEY 的文字表）改成「逐行解析、欄位位置從表頭找」。
 * 原本用固定行長切，但各驅動與編譯選項的欄位不同：開了 802.11k 會多「BcnRept」欄，
 * 而且表頭與資料列的欄寬不一樣（表頭 10、資料 7），WPS、MWDS 也會加欄位；
 * 行長一不同就整個錯位，連換行都切進輸出的字串，頁面無法解析。
 */

/* 在表頭找完整的欄名（前後是行首／空白），回傳起始位置；找不到回傳 -1。prefix=1 時只比對開頭 */
static int
ssurv_col(const char *hdr, const char *name, int prefix)
{
	const char *p = hdr;
	size_t n = strlen(name);

	while ((p = strstr(p, name)) != NULL) {
		if ((p == hdr || p[-1] == ' ') &&
		    (prefix || p[n] == ' ' || p[n] == '\0' || p[n] == '\r'))
			return (int)(p - hdr);
		p += n;
	}
	return -1;
}

/* 表頭中位置 pos 之後的下一欄起點（找不到回傳 -1） */
static int
ssurv_next_col(const char *hdr, int pos)
{
	const char *p = hdr + pos;

	while (*p && *p != ' ')
		p++;
	while (*p == ' ')
		p++;
	return (*p && *p != '\r') ? (int)(p - hdr) : -1;
}

/* 取出 line[from, to) 並去掉前後空白；to < 0 表示到行尾 */
static void
ssurv_field(const char *line, int len, int from, int to, char *out, size_t outlen)
{
	int i, j;

	out[0] = '\0';
	if (from < 0 || from >= len)
		return;
	if (to < 0 || to > len)
		to = len;
	while (from < to && line[from] == ' ')
		from++;
	while (to > from && (line[to - 1] == ' ' || line[to - 1] == '\r'))
		to--;
	for (i = from, j = 0; i < to && j < (int)outlen - 1; i++, j++)
		out[j] = line[i];
	out[j] = '\0';
}

static int
ssurv_is_mac(const char *s)
{
	int i;

	if (strlen(s) != 17)
		return 0;
	for (i = 0; i < 17; i++) {
		if ((i % 3) == 2) {
			if (s[i] != ':')
				return 0;
		} else if (!isxdigit((unsigned char)s[i]))
			return 0;
	}
	return 1;
}

/* 驅動遇到非英數的名稱（中文…）會印成 0x 開頭的十六進位；還原成原本的位元組 */
static void
ssurv_unhex(char *s)
{
	size_t i, n = strlen(s);

	if (n < 4 || (n & 1) || s[0] != '0' || (s[1] != 'x' && s[1] != 'X'))
		return;
	for (i = 2; i < n; i++)
		if (!isxdigit((unsigned char)s[i]))
			return;
	for (i = 2; i < n; i += 2) {
		char h[3] = { s[i], s[i + 1], 0 };
		s[i / 2 - 1] = (char)strtol(h, NULL, 16);
	}
	s[n / 2 - 1] = 0;
}

/* 名稱欄寬 33，十六進位的中文名（6 個字以上）會更長，把後面的欄位往右擠。
 * 用 BSSID 找出這一行往右移了幾格；找不到 MAC 回 -1（這行不是資料） */
static int
ssurv_shift(const char *line, int len, int col_b)
{
	char b[24];
	int k;

	for (k = 0; k <= 40 && col_b + k + 17 <= len; k++) {
		memcpy(b, line + col_b + k, 17);
		b[17] = '\0';
		if (ssurv_is_mac(b))
			return k;
	}
	return -1;
}

/* 把驅動的掃描表輸出成 [["SSID","BSSID","頻道","訊號"], ...]（跟原本的格式相同） */
static int
ssurv_print(webs_t wp, char *buf, int buflen)
{
	const char *empty = "[\"\", \"\", \"\", \"\"]";
	char *line, *nl, *end;
	char hdr[512];
	char f_ssid[80], f_bssid[24], f_ch[8], f_sig[16], ssid_str[256];
	int col_ch = -1, col_ssid = -1, col_ssid_end = -1, col_bssid = -1;
	int col_sig = -1, have_hdr = 0, count = 0, ret = 0, len, ch, sh;

	if (buflen < 0)
		buflen = 0;
	buf[buflen] = '\0';
	end = buf + buflen;

	ret += websWrite(wp, "[");
	for (line = buf; line < end && *line; line = nl ? nl + 1 : end) {
		nl = strchr(line, '\n');
		len = nl ? (int)(nl - line) : (int)strlen(line);
		if (len <= 0)
			continue;

		if (!have_hdr) {
			if (len >= (int)sizeof(hdr))
				continue;
			memcpy(hdr, line, len);
			hdr[len] = '\0';
			col_bssid = ssurv_col(hdr, "BSSID", 0);
			col_ssid = ssurv_col(hdr, "SSID", 0);
			col_ch = ssurv_col(hdr, "Ch", 0);
			col_sig = ssurv_col(hdr, "Sig", 1);	/* Signal(%)，有些驅動拼成 Siganl(%) */
			if (col_bssid < 0 || col_ssid < 0 || col_ch < 0)
				continue;
			col_ssid_end = ssurv_next_col(hdr, col_ssid);
			have_hdr = 1;
			continue;
		}

		/* BSSID 一定是 17 個字元的 MAC；不是就跳過這行（避免錯位的資料進到頁面） */
		sh = ssurv_shift(line, len, col_bssid);
		if (sh < 0)
			continue;
		ssurv_field(line, len, col_bssid + sh, col_bssid + sh + 17, f_bssid, sizeof(f_bssid));
		ssurv_field(line, len, col_ch, col_ssid, f_ch, sizeof(f_ch));
		ch = atoi(f_ch);
		if (ch <= 0 || ch > 233)
			continue;
		/* SSID 欄寬固定（33），可能含空白；只去掉尾端空白 */
		ssurv_field(line, len, col_ssid, sh ? col_bssid + sh : col_ssid_end, f_ssid, sizeof(f_ssid));
		/* 訊號只取數字：表頭的「Signal(%)」與下一欄「W-Mode」之間沒有空白，不能用欄界切 */
		f_sig[0] = '\0';
		if (col_sig >= 0 && col_sig + sh < len) {
			int i = col_sig + sh, j = 0;
			while (i < len && line[i] == ' ')
				i++;
			if (i < len && line[i] == '-')
				f_sig[j++] = line[i++];
			while (i < len && isdigit((unsigned char)line[i]) && j < (int)sizeof(f_sig) - 1)
				f_sig[j++] = line[i++];
			f_sig[j] = '\0';
		}

		memset(ssid_str, 0, sizeof(ssid_str));
		ssurv_unhex(f_ssid);	/* padavan-tw：中文等名稱 */
		char_to_ascii(ssid_str, f_ssid);
		if (!ssid_str[0])
			strcpy(ssid_str, "%28hidden%29");	/* padavan-tw：隱藏名稱（原本顯示 ???） */

		ret += websWrite(wp, "%s[\"%s\", \"%s\", \"%d\", \"%s\"]",
			count ? ", " : "", ssid_str, f_bssid, ch, f_sig);
		count++;
	}

	if (count < 1)
		ret += websWrite(wp, "%s", empty);
	ret += websWrite(wp, "]");
	return ret;
}

#if BOARD_HAS_5G_RADIO
/*
 * 台灣的 5G 頻道表平常沒有 144（自動選頻時連 100-144 都沒有，見 rc 的 ralink.c），
 * 主路由器用這些頻道就搜尋不到。掃描時暫時換成 Region 13（36-64,100-144,149-165），掃完換回來。
 * 中繼模式（mode_x 3、4）平常就是 13，不用換。tw-wifi-acs 也是這樣做。
 */
static int
ssurv_region(int region)
{
	int i;

	for (i = 0; i < 3; i++) {
		if (doSystem("iwpriv %s set CountryRegionABand=%d >/dev/null 2>&1", IFNAME_5G_MAIN, region) == 0)
			return 0;
		sleep(1);
	}
	return -1;
}
#endif

/* 請驅動掃描並取回結果；失敗回傳 -1 */
static int
ssurv_get_raw(const char *ifname, char *data, int datalen)
{
	struct iwreq wrq;

#if defined (BOARD_MT7615_DBDC)
	memset(data, 0, 32);
	strcpy(data, "ClearSiteSurvey=1");
	wrq.u.data.length = strlen(data)+1;
	wrq.u.data.pointer = data;
	wrq.u.data.flags = 0;
	if (wl_ioctl(ifname, RTPRIV_IOCTL_SET, &wrq) < 0) {
		dbg("Clean Site Survey fails\n");
		return -1;
	}
	sleep(1);
#endif

	memset(data, 0, 32);
	strcpy(data, "SiteSurvey=1");
	wrq.u.data.length = strlen(data)+1;
	wrq.u.data.pointer = data;
	wrq.u.data.flags = 0;
	if (wl_ioctl(ifname, RTPRIV_IOCTL_SET, &wrq) < 0) {
		dbg("Site Survey fails\n");
		return -1;
	}

	sleep(5);

	memset(data, 0, datalen);
	wrq.u.data.length = datalen - 1;	/* 留一個位置放結尾 '\0' */
	wrq.u.data.pointer = data;
	wrq.u.data.flags = 0;
	if (wl_ioctl(ifname, RTPRIV_IOCTL_GSITESURVEY, &wrq) < 0) {
		dbg("errors in getting site survey result\n");
		return -1;
	}

	return (wrq.u.data.length < datalen) ? wrq.u.data.length : datalen - 1;
}

static int
ssurv_get(const char *ifname, char *data, int datalen)
{
#if BOARD_HAS_5G_RADIO
	int m = nvram_wlan_get_int(1, "mode_x");

	if (strcmp(ifname, IFNAME_5G_MAIN) == 0 && m != 3 && m != 4 &&
	    strcmp(nvram_wlan_get(1, "country_code"), "TW") == 0 && ssurv_region(13) == 0) {
		int len = ssurv_get_raw(ifname, data, datalen);

		ssurv_region(nvram_wlan_get_int(1, "channel") == 0 ? 0 : 7);
		return len;
	}
#endif
	return ssurv_get_raw(ifname, data, datalen);
}

/* 新頁面的掃描（/tw_api.asp?q=apscan&b=5 或 2）：多了加密方式，訊號換成 dBm */
int
tw_api_apscan(webs_t wp, int is_aband)
{
	char *data, *line, *nl, *end, hdr[512];
	int col_ch = -1, col_ssid = -1, e_ssid = -1, col_b = -1, col_sec = -1, col_sig = -1, e_sec = -1;
	int len, n = 0, have = 0;
	const int cap = 16384;

#if !BOARD_HAS_5G_RADIO
	is_aband = 0;
#endif
	data = malloc(cap);
	len = data ? ssurv_get(is_aband ? IFNAME_5G_MAIN : IFNAME_2G_MAIN, data, cap) : -1;
	if (len < 0) {
		free(data);
		websWrite(wp, "{\"ok\":false,\"error\":\"scan\",\"list\":[]}");
		return 0;
	}
	data[len] = 0;
	end = data + len;
	websWrite(wp, "{\"ok\":true,\"available\":true,\"region\":\"%.2s\",\"list\":[", nvram_wlan_get(is_aband, "country_code"));
	for (line = data; line < end && *line; line = nl ? nl + 1 : end) {
		char ssid[80], b[24], sch[8], sec[40], js[480], *p;
		int l, ch, pct, dbm, wpa, bad, k, sh;

		nl = strchr(line, '\n');
		l = nl ? (int)(nl - line) : (int)strlen(line);
		if (l <= 0)
			continue;
		if (!have) {
			if (l >= (int)sizeof(hdr))
				continue;
			memcpy(hdr, line, l);
			hdr[l] = 0;
			col_b = ssurv_col(hdr, "BSSID", 0);
			col_ssid = ssurv_col(hdr, "SSID", 0);
			col_ch = ssurv_col(hdr, "Ch", 0);
			col_sec = ssurv_col(hdr, "Security", 0);
			col_sig = ssurv_col(hdr, "Sig", 1);
			if (col_b < 0 || col_ssid < 0 || col_ch < 0 || col_sec < 0 || col_sig < 0)
				continue;
			e_ssid = ssurv_next_col(hdr, col_ssid);
			e_sec = ssurv_next_col(hdr, col_sec);
			have = 1;
			continue;
		}
		sh = ssurv_shift(line, l, col_b);
		if (sh < 0)
			continue;
		ssurv_field(line, l, col_b + sh, col_b + sh + 17, b, sizeof(b));
		ssurv_field(line, l, col_ch, col_ssid, sch, sizeof(sch));
		ch = atoi(sch);
		if (ch <= 0 || ch > 233)
			continue;
		ssurv_field(line, l, col_ssid, sh ? col_b + sh : e_ssid, ssid, sizeof(ssid));
		ssurv_unhex(ssid);
		ssurv_field(line, l, col_sec + sh, e_sec + sh, sec, sizeof(sec));
		pct = col_sig + sh < l ? atoi(line + col_sig + sh) : 0;
		/* 驅動的百分比換回 dBm（RTMPCommSiteSurveyData 的反函數；100 % 是 -50 dBm 以上） */
		dbm = pct >= 100 ? -50 : pct >= 24 ? -80 + (pct - 24) * 10 / 26 : -90 + pct * 10 / 26;
		wpa = strstr(sec, "WPA2PSK") ? 2 : strstr(sec, "WPAPSK") ? 1 : 0;
		/* 中繼只支援 WPA／WPA2 密碼與沒有密碼：企業版、純 WPA3、WEP 接不上 */
		bad = !wpa && strncmp(sec, "NONE", 4) != 0 && strncmp(sec, "OPEN/NONE", 9) != 0;

		for (p = ssid, k = 0; *p && k < (int)sizeof(js) - 8; p++) {
			unsigned char u = (unsigned char)*p;
			if (u == '"' || u == '\\') {
				js[k++] = '\\';
				js[k++] = u;
			} else if (u < 0x20 || u == '<')
				k += sprintf(js + k, "\\u%04x", u);
			else
				js[k++] = u;
		}
		js[k] = 0;
		for (k = 0; b[k]; k++)
			b[k] = toupper((unsigned char)b[k]);
		websWrite(wp, "%s{\"ssid\":\"%s\",\"bssid\":\"%s\",\"band\":%d,\"ch\":%d,\"rssi\":%d,\"wpa\":%d,\"enc\":\"%s\",\"lock\":%s,\"bad\":%s}",
			n++ ? "," : "", js, b, is_aband ? 5 : 2, ch, dbm, wpa, strstr(sec, "AES") ? "aes" : "tkip",
			(wpa || bad) ? "true" : "false", bad ? "true" : "false");
	}
	websWrite(wp, "]}");
	free(data);
	return 0;
}

/* 切換 AP 角色前先存一份，連不到主路由器時 rc 會還原（tw_aplink.c 的 tw_ap_try_check()） */
void
tw_ap_save_prev(int reboot)
{
	static const char *keys[] = { TW_AP_TRY_KEYS, NULL };
	char name[64];
	int i;

	/* 上一次還沒確認成功：保留更早那份，才回得到真的能用的設定 */
	if (!nvram_match("tw_ap_try", "1"))
		for (i = 0; keys[i]; i++) {
			snprintf(name, sizeof(name), "twp_%s", keys[i]);
			nvram_set(name, nvram_safe_get(keys[i]));
		}
	nvram_set("tw_ap_try", "1");
	nvram_set("tw_ap_reverted", "0");
	nvram_set_int_temp("tw_ap_try_boot", reboot);
	nvram_set_int_temp("tw_ap_try_until", (int)uptime() + 300);
}

#if BOARD_HAS_5G_RADIO
int
ej_wl_scan_5g(int eid, webs_t wp, int argc, char **argv)
{
	char data[8192];
	int len = ssurv_get(IFNAME_5G_MAIN, data, sizeof(data));

	if (len < 0)
		return websWrite(wp, "[[\"\", \"\", \"\", \"\"]]");
	return ssurv_print(wp, data, len);
}
#endif

int
ej_wl_scan_2g(int eid, webs_t wp, int argc, char **argv)
{
	char data[8192];
	int len = ssurv_get(IFNAME_2G_MAIN, data, sizeof(data));

	if (len < 0)
		return websWrite(wp, "[[\"\", \"\", \"\", \"\"]]");
	return ssurv_print(wp, data, len);
}

#if BOARD_HAS_5G_RADIO
int
ej_wl_bssid_5g(int eid, webs_t wp, int argc, char **argv)
{
	char bssid[32] = {0};
	unsigned char mac[8];

	snprintf(bssid, sizeof(bssid), "%s", nvram_safe_get("wl_macaddr"));
	if (get_interface_hwaddr(IFNAME_5G_MAIN, mac) == 0)
	{
		sprintf(bssid, "%02X:%02X:%02X:%02X:%02X:%02X",
			mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
	}

	websWrite(wp, "function get_bssid_ra0() { return '%s';}\n", bssid);

	return 0;
}
#endif

int
ej_wl_bssid_2g(int eid, webs_t wp, int argc, char **argv)
{
	char bssid[32] = {0};
	unsigned char mac[8];

	snprintf(bssid, sizeof(bssid), "%s", nvram_safe_get("rt_macaddr"));

#if defined(USE_RT3352_MII)
	if (nvram_get_int("inic_disable") != 1)
	{
#endif
		if (get_interface_hwaddr(IFNAME_2G_MAIN, mac) == 0)
		{
			sprintf(bssid, "%02X:%02X:%02X:%02X:%02X:%02X",
				mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
		}
#if defined(USE_RT3352_MII)
	}
#endif

	websWrite(wp, "function get_bssid_rai0() { return '%s';}\n", bssid);

	return 0;
}


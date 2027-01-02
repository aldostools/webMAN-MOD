#include <stdio.h>
#include <string.h>
#include <lv2/sysfs.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/process.h>
#include <untar.h>
#include <un7zip.h>
#include <unrar.h>

#include "gui.h"

#define RETROARCH0	"/dev_hdd0//game/RRSX00001/USRDIR/cores"
#define RETROARCH1	"/dev_hdd0//game/RETROARCH/USRDIR/cores"
#define RETROARCH2	"/dev_hdd0//game/SSNE10000/USRDIR/cores"
#define RETROARCH3	"/dev_hdd0//game/SSNE10001/USRDIR/cores"

#define SHOWTIME	"/dev_hdd0//game/HTSS00003/USRDIR/movian.self"

#define VIDEO_EXTENSIONS ".MKV|.MP4|.AVI|.MPG|.MPEG|.MOV|.M2TS|.VOB|.FLV|.WMV|.ASF|.DIVX|.XVID|.PAM|.BIK|.BINK|.VP6|.MTH|.3GP|.RMVB|.OGM|.OGV|.M2T|.MTS|.TS|.TSV|.TSA|.TTS|.RM|.RV|.VP3|.VP5|.VP8|.264|.M1V|.M2V|.M4B|.M4P|.M4R|.M4V|.MP4V|.MPE|.BDMV|.DVB|.WEBM|.NSV"
#define AUDIO_EXTENSIONS ".MP3|.WAV|.WMA|.AAC|.AC3|.AT3|.OGG|.OGA|.MP2|.MPA|.M4A|.FLAC|.RA|.RAM|.AIF|.AIFF|.MOD|.S3M|.XM|.IT|.MTM|.STM|.UMX|.MO3|.NED|.669|.MP1|.M1A|.M2A|.M4B|.AA3|.OMA|.AIFC"

#include <arpa/inet.h>

#define ssend(socket, str) send(socket, str, strlen(str), 0)

#define BUF_LEN		2048
#define MAX_LEN		2047

#include "zip_util.h"

static int sys_fs_mount(char const* deviceName, char const* deviceFileSystem, char const* devicePath, int writeProt)
{
	lv2syscall8(837, (u64) deviceName, (u64) deviceFileSystem, (u64) devicePath, 0, (u64) writeProt, 0, 0, 0 );
	return_to_user_prog(int);
}

static int connect_to_webman()
{
	struct sockaddr_in sin;
	int s;

	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = 0x7F000001;	//127.0.0.1 (localhost)
	sin.sin_port = htons(80);			//http port (80)
	s = socket(AF_INET, SOCK_STREAM, 0);
	if(s < 0)
	{
		return -1;
	}

	if(connect(s, (struct sockaddr *)&sin, sizeof(sin)) < 0)
	{
		return -1;
	}

	return s;
}

static char h2a(char hex)
{
	char c = hex;
	if(c>=0 && c<=9)
		c += '0';
	else if(c>=10 && c<=15)
		c += 0x57; //a-f
	return c;
}

static void urldec(char *url)
{
	if(strchr(url, '%'))
	{
		u16 pos = 0; char c;
		for(u16 i = 0; url[i] >= ' '; i++, pos++)
		{
			if(url[i] == '+')
				url[pos] = ' ';
			else if(url[i] != '%')
				url[pos] = url[i];
			else
			{
				url[pos] = 0; u8 n = 2; if(url[i+1]=='u') {i++, n+=2;}
				while(n--)
				{
					url[pos] <<= 4, c = (url[++i] | 0x20);
					if(c >= '0' && c <= '9') url[pos] += c -'0';	  else
					if(c >= 'a' && c <= 'f') url[pos] += c -'a' + 10;
				}
			}
		}
		url[pos] = 0;
	}
}
static void urlenc(char *dst, char *src)
{
	size_t j = 0;
	size_t n = strlen(src);
	for(size_t i = 0; i < n; i++, j++)
	{
		if(j >= MAX_LEN) {j = MAX_LEN; break;}

			 if(src[i]==' ') {dst[j++] = '%'; dst[j++] = '2'; dst[j] = '0';}
		else if(src[i] & 0x80)
		{
			dst[j++] = '%';
			dst[j++] = h2a((unsigned char)src[i]>>4);
			dst[j]   = h2a(src[i] & 0xf);
		}
		else if(src[i] == '"') {dst[j++] = '%'; dst[j++] = '2'; dst[j] = '2';}
		else if(src[i] == '#') {dst[j++] = '%'; dst[j++] = '2'; dst[j] = '3';}
		else if(src[i] == '%') {dst[j++] = '%'; dst[j++] = '2'; dst[j] = '5';}
		else if(src[i] == '&') {dst[j++] = '%'; dst[j++] = '2'; dst[j] = '6';}
		else if(src[i] == '\''){dst[j++] = '%'; dst[j++] = '2'; dst[j] = '7';}
		else if(src[i] == '+') {dst[j++] = '%'; dst[j++] = '2'; dst[j] = 'B';}
		else if(src[i] == '?') {dst[j++] = '%'; dst[j++] = '3'; dst[j] = 'F';}
		else dst[j] = src[i];
	}
	dst[j] = '\0';

	sprintf(src, "%s", dst);
}

static bool isdir(const char *path)
{
	struct stat s;
	if(stat(path, &s) == 0)
		return ((s.st_mode & S_IFDIR) != 0);
	else
		return 0;
}

static bool not_exists(const char *path)
{
	struct stat s;
	return (stat(path, &s) != 0);
}

static bool file_exists(const char *path)
{
	struct stat s;
	return (stat(path, &s) == 0);
}

static void log_file(const char *path, const char *text)
{
	FILE *fp = fopen(path,	"wb");
	fwrite((void *) text, 1, strlen(text), fp);
	fclose(fp);
}

static bool has(const char *a, const char *b)
{
	const char *ROMS[5] = { "/ROMS/", "/ROMS_1/", "/ROMS_2/", "/ROMS_3/", "/ROMS_4/"};
	char *found;
	for(u8 i = 0; i < 5; i++)
	{
		found = strcasestr(a, ROMS[i]);
		if(found)
			return !strncasecmp(found + strlen(ROMS[i]), b, strlen(b));
	}
	return false;
}

int main(int argc, const char* argv[])
{
	char path[BUF_LEN], url[BUF_LEN], param[BUF_LEN];
	char *p;

	FILE *fp;

	fp = fopen("/dev_bdvd/PS3_GAME/USRDIR/launch.txt", "rb");
	if(!fp)
		fp = fopen("/dev_hdd0//game/PKGLAUNCH/USRDIR/launch.txt", "rb");

	memset(path,  BUF_LEN, 0);
	memset(param, BUF_LEN, 0);
	memset(url,   BUF_LEN, 0);

	if (fp)
	{
		fread((void *) path, 1, MAX_LEN, fp);
		fclose(fp);

		if(*path)
		{
			p = strstr(path, "\n"); if(p) {*p = 0; if(*param == 0) sprintf(param, "%s", p + 1);  p = strstr(param, "\n"); if(p) *p = 0;}
			p = strstr(path, "\r"); if(p) {*p = 0; if(*param == 0) sprintf(param, "%s", p + 1);} p = strstr(param, "\r"); if(p) *p = 0;

			if(not_exists(path))
			{
				char *retroArch = strstr(path,  "/game/SSNE10000");
				if(retroArch) memcpy(retroArch, "/game/RETROARCH", 15);
				if(not_exists(path))
				{
					char *retroArch = strstr(path,  "/game/RETROARCH");
					if(retroArch) memcpy(retroArch, "/game/SSNE10001", 15);
				}
			}
			if(!strncmp(path, "GET ", 4))
				{urlenc(url, path); sprintf(url, "%s HTTP/1.0\r\n", path);}
			else
			if(!strncmp(path, "http://127.0.0.1/", 17) || !strncmp(path, "http://localhost/", 17))
				{urlenc(url, path); sprintf(url, "GET %s HTTP/1.0\r\n", path + 16);}
			else
			if((*path == '/') && (strstr(path, ".ps3") != NULL))
				{urlenc(url, path); sprintf(url, "GET %s HTTP/1.0\r\n", path);}
			else
			if((*path == '/') && (strstr(path, "_ps3") != NULL))
				{urlenc(url, path); sprintf(url, "GET %s HTTP/1.0\r\n", path);}
			else
			if(!strncmp(path, "/mount.ps2/", 11))
				{urlenc(url, path); sprintf(url, "GET %s HTTP/1.0\r\n", path);}
			else
			if(!strncmp(path, "/mount_ps2/", 11))
				{urlenc(url, path); sprintf(url, "GET %s HTTP/1.0\r\n", path);}
			else
			if((!strncmp(path, "/dev_", 5) || !strncmp(path, "/net", 4)) && ((strstr(path, "/GAME") != NULL) || (strstr(path, "/PS3ISO") != NULL) || (strstr(path, "/PSXISO") != NULL) || (strstr(path, "/PS2ISO") != NULL) || (strstr(path, "/PSPISO") != NULL) || (strstr(path, "/DVDISO") != NULL) || (strstr(path, "/BDISO") != NULL) || (strstr(path, ".ntfs[") != NULL)))
				{urlenc(url, path); sprintf(url, "GET /mount_ps3%s HTTP/1.0\r\n", path);}
		}
	}
	else
		return 0; // launch.txt was not found

	///////////////////////
	// init screen display
	///////////////////////
	Init_Graph();

	cls();

	///////////////////////
	// process path + param
	///////////////////////
	if(strstr(path, "/EBOOT.BIN") || strstr(path, ".self") || strstr(path, ".SELF")) goto exec;

	///////////////////////
	// zip path to param
	///////////////////////
	if(*param && isdir(path) && strcasestr(param, ".zip") != NULL)
	{
		sprintf(url, "Zipping %s", path);
		DrawString(20, 180+24, url);
		sprintf(url, "To %s", param);
		DrawString(20, 180+72, url);
		SetFontAutoCenter(0);
		tiny3d_Flip();

		strcpy(url, path); if(strrchr(url, '/')) { *(strrchr(url, '/')) = 0; }
		zip_directory(url, path, param);
		return 0;
	}

	//////////////
	// extract ISO
	//////////////
	int flen = strlen(path) - 4; if(flen < 0) flen = 0;
	char *ext = path + flen; if(ext[1] == '.') ++ext;

	bool is_zip = (strcasestr(ext, ".zip") == ext);
	bool is_rar = (strcasestr(ext, ".rar") == ext);
	bool is_7z  = (strcasestr(ext, ".7z")  == ext);
	bool is_bz2 = (strcasestr(ext, ".bz2") == ext);
	bool is_tar = (strcasestr(ext, ".tar") == ext);
	bool is_tgz = (strcasestr(ext, ".tgz") == ext) || (strcasestr(ext, ".gz") == ext);

	char *dest_path = param, *dest_file = NULL;
	if(*dest_path != '/')
	{
		urldec(path);

		if(strstr(path, "/PSXISO")) {sprintf(dest_path, "/dev_hdd0/tmp/extract/PSXISO/"); dest_file = (char*)"/dev_hdd0/PSXISO/~tmp.iso";}
		if(strstr(path, "/PSPISO")) {sprintf(dest_path, "/dev_hdd0/tmp/extract/PSPISO/"); dest_file = (char*)"/dev_hdd0/PSPISO/~tmp.iso";}
		if(strstr(path, "/PS2ISO")) {sprintf(dest_path, "/dev_hdd0/tmp/extract/PS2ISO/"); dest_file = (char*)"/dev_hdd0/PS2ISO/~tmp.iso";}
		if(strstr(path, "/PS3ISO")) {sprintf(dest_path, "/dev_hdd0/tmp/extract/PS3ISO/"); dest_file = (char*)"/dev_hdd0/PS3ISO/~tmp.iso";}
		if(strstr(path, "/DVDISO")) {sprintf(dest_path, "/dev_hdd0/tmp/extract/DVDISO/"); dest_file = (char*)"/dev_hdd0/DVDISO/~tmp.iso";}
		if(strstr(path, "/BDISO"))  {sprintf(dest_path, "/dev_hdd0/tmp/extract/BDISO/");  dest_file = (char*)"/dev_hdd0/BDISO/~tmp.iso";}

		if((is_zip || is_rar || is_bz2 || is_tgz || is_tar || is_7z) && (*dest_path == '/'))
		{
			mkdir("/dev_hdd0/tmp", 0666);
			mkdir("/dev_hdd0/tmp/extract", 0666);
			mkdirs(dest_path, 1, strlen(dest_path));

			sprintf(url, "%s%s", dest_path, "last_archive.log");
			if(file_exists(url))
			{
				fp = fopen(url, "rb");
				fread((void *) url, 1, MAX_LEN, fp);
				fclose(fp);
			}

			// extract archive
			if(strncmp(url, path, strlen(path) - 2))
			{
				// clean extract folder
				int fd; sysFSDirent dir;
				sysLv2FsOpenDir(dest_path, &fd);
				if(fd >= 0)
				{
					size_t read;
					while(!sysLv2FsReadDir(fd, &dir, &read) && read)
						if(dir.d_name[0] != '.') {sprintf(url, "%s%s", dest_path, dir.d_name); sysLv2FsUnlink(url);}
					sysLv2FsCloseDir(fd);
				}

				// clean temp mount file
				sysLv2FsUnlink("/dev_hdd0/PSXISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/PSPISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/PS2ISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/PS3ISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/DVDISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/BDISO/~tmp.iso");

				// Show message
				sprintf(url, "Extracting %s", path);
				DrawString(20, 216+24, url);
				SetFontAutoCenter(0);
				tiny3d_Flip();

				// log last extracted archive
				sprintf(url, "%s%s", dest_path, "last_archive.log");
				log_file(url, path);

				// extract archive
				if(is_zip)
					extract_zip(path, dest_path);
				else if(is_7z)
					Extract7zFile(path, dest_path);
				else if(is_bz2)
					untar_bz2(path, dest_path);
				else if(is_tgz)
					untar_gz(path, dest_path);
				else if(is_tar)
					untar(path, dest_path);
			}

			// find ISO
			{
				*path = 0;
				int fd; sysFSDirent dir;
				sysLv2FsOpenDir(dest_path, &fd);
				if(fd >= 0)
				{
					char *ext; size_t read;

					while(!sysLv2FsReadDir(fd, &dir, &read) && read)
					{
						ext = dir.d_name + dir.d_namlen - 4;
						if(dir.d_namlen > 4)
							if(strcasestr(".iso|.bin|.cue|.img|.mdf", ext))
							{
								sprintf(path, "%s/%s", dest_path, dir.d_name);
								if(dest_file && file_exists(path))
								{
									sysLv2FsLink(path, dest_file);
									strcpy(path, dest_file);
								}
								break;
							}
					}
					sysLv2FsCloseDir(fd);
				}
			}

			if(*path)
				{urlenc(url, path); sprintf(url, "GET /mount_ps3%s HTTP/1.0\r\n", path);}
			else
			{
				// clean extract folder
				int fd; sysFSDirent dir;
				sysLv2FsOpenDir(dest_path, &fd);
				if(fd >= 0)
				{
					size_t read;
					while(!sysLv2FsReadDir(fd, &dir, &read) && read)
						if(dir.d_name[0] != '.') {sprintf(url, "%s%s", dest_path, dir.d_name); sysLv2FsUnlink(url);}
					sysLv2FsCloseDir(fd);
				}

				// clean temp mount file
				sysLv2FsUnlink("/dev_hdd0/PSXISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/PSPISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/PS2ISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/PS3ISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/DVDISO/~tmp.iso");
				sysLv2FsUnlink("/dev_hdd0/BDISO/~tmp.iso");

				*url = *path = 0; // do nothing & exit
			}
		}
	}

	//////////////
	// process URL
	//////////////
	if(*url)
	{
		int s = connect_to_webman();
		if(s >= 0) ssend(s, url);

		// log last URL sent to webman
		log_file("/dev_hdd0//game/PKGLAUNCH/USRDIR/url.txt", url);
		return 0;
	}

	if(not_exists(path)) return 0; // path must exists

	///////////////////////
	// extract archive
	///////////////////////
	if((is_zip && ((*param == '/') || (strstr(path, "/PS3~") != NULL))) ||
		is_rar || is_bz2 || is_tgz || is_tar || is_7z )
	{
		char *dest_path = param;

		char *filename = strrchr(path, '/');
		if(filename)
		{
			++filename;
			if(!strncmp(filename, "PS3~", 4))
			{
				int len = sprintf(dest_path, "/%s", filename + 4);
				for(int i = 1; i < len; i++) if(*(dest_path + i) == '~') *(dest_path + i) = '/';
				*(dest_path + len - (is_7z ? 3 : 4)) = 0; // remove zip

				if(!strncmp(dest_path, "/dev_blind/", 11))
					sys_fs_mount("CELL_FS_IOS:BUILTIN_FLSH1", "CELL_FS_FAT", "/dev_blind", 0);
			}
			else if(*dest_path != '/')
			{
				char old = *filename; *filename = 0;
				sprintf(dest_path, "%s", path);
				*filename = old;
			}
		}

		if(*dest_path == '/')
		{
			int len = strlen(dest_path); if(len > 0) --len;
			if(dest_path[len] != '/') strcat(dest_path, "/");

			// Show message
			sprintf(url, "Extracting %s", path);
			DrawString(20, 216+24, url);
			sprintf(url, "To %s", dest_path);
			DrawString(20, 248+24, url);
			SetFontAutoCenter(0);
			tiny3d_Flip();

			if(is_zip)
				extract_zip(path, dest_path);
			else if(is_7z)
				Extract7zFile(path, dest_path);
			else if(is_bz2)
				untar_bz2(path, dest_path);
			else if(is_tgz)
				untar_gz(path, dest_path);
			else if(is_tar)
				untar(path, dest_path);
			else if(is_rar && file_exists("/dev_hdd0//game/PKGLAUNCH/USRDIR/unrar.self"))
			{
				char* launchargv[3];
				memset(launchargv, 0, sizeof(launchargv));

				p = strstr(param, "\n"); if(p) *p = 0;
				p = strstr(param, "\r"); if(p) *p = 0;

				launchargv[0] = (char*)malloc(strlen(path) + 1); strcpy(launchargv[0], path);
				launchargv[1] = (char*)malloc(strlen(dest_path) + 1); strcpy(launchargv[1], dest_path);
				launchargv[2] = NULL;

				sysProcessExitSpawn2("/dev_hdd0//game/PKGLAUNCH/USRDIR/unrar.self", (char const**)launchargv, NULL, NULL, 0, 3071, SYS_PROCESS_SPAWN_STACK_SIZE_1M);
			}
		}

		return 0;
	}

	// find executable
	if(*param == 0)
	{
		const char retro[4][40] = {RETROARCH0, RETROARCH1, RETROARCH2, RETROARCH3};
		const char sufix[4][24] = {"_libretro_psl1ght.SELF", "_libretro_ps3.SELF", "_libretro_ps3.SELF", "_libretro_psl1ght.SELF"};

		sprintf(param, "%s", path);

		if(strstr(path, "/dev_bdvd/") == path) sprintf(path, "/ROMS/%s", param + 10);

		char *RETROARCH;
		for(int i = 0; i < 4; i++)
		{
			RETROARCH = (char*)retro[i];

			if(not_exists(RETROARCH)) continue;

			if(has(path, "SNES/"))
			{
									 sprintf(path, "%s/snes9x2010%s",		RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/snes9x_next%s",		RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/snes9x2005_plus%s",	RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/snes9x2005%s",		RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/snes9x%s",			RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mednafen_snes%s",	RETROARCH, sufix[i]);
			}
			else
			if(has(path, "SNES9X/"))	 sprintf(path, "%s/snes9x%s",			RETROARCH, sufix[i]); else
			if(has(path, "SNES9X2005/")) sprintf(path, "%s/snes9x2005%s",		RETROARCH, sufix[i]); else
			if(has(path, "SNES9X2005P")) sprintf(path, "%s/snes9x2005_plus%s",	RETROARCH, sufix[i]); else
			if(has(path, "SNES9X2010/")) sprintf(path, "%s/snes9x2010%s",		RETROARCH, sufix[i]); else
			if(has(path, "SNES9X_NEXT/"))sprintf(path, "%s/snes9x_next%s",		RETROARCH, sufix[i]); else
			if(has(path, "MSNES/"))		 sprintf(path, "%s/mednafen_snes%s",	RETROARCH, sufix[i]); else

			if(has(path, "NES/"))
			{
									 sprintf(path, "%s/fceumm%s",   RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/nestopia%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/quicknes%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "FCEUMM/"))   sprintf(path, "%s/fceumm%s",   RETROARCH, sufix[i]);		else
			if(has(path, "NESTOPIA/")) sprintf(path, "%s/nestopia%s", RETROARCH, sufix[i]);		else
			if(has(path, "QNES/"))	   sprintf(path, "%s/quicknes%s", RETROARCH, sufix[i]);		else
			if(has(path, "QUICKNES/")) sprintf(path, "%s/quicknes%s", RETROARCH, sufix[i]);		else

			if(has(path, "GEN"))
			{
									 sprintf(path, "%s/genesis_plus_gx_wide%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/genesis_plus_gx%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/picodrive%s",	   RETROARCH, sufix[i]);
			}
			else
			if(has(path, "MEGAD"))
			{
									 sprintf(path, "%s/genesis_plus_gx_wide%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/genesis_plus_gx%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/picodrive%s",	   RETROARCH, sufix[i]);
			}
			else
			if(has(path, "MASTER"))
			{
									 sprintf(path, "%s/genesis_plus_gx_wide%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/genesis_plus_gx%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/picodrive%s",	   RETROARCH, sufix[i]);
			}
			else
			if(has(path, "SEGACD"))
			{
									 sprintf(path, "%s/picodrive%s",	   RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/genesis_plus_gx_wide%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/genesis_plus_gx%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "PICO")) sprintf(path, "%s/picodrive%s",	RETROARCH, sufix[i]); else
			if(has(path, "GG")) sprintf(path, "%s/gearsystem%s",	RETROARCH, sufix[i]); else

			if(has(path, "GBA/"))
			{
									 sprintf(path, "%s/mgba%s",	 RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/vba_next%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/gpsp%s",	 RETROARCH, sufix[i]);
			}
			else
			if(has(path, "MGBA/")) sprintf(path, "%s/mgba%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "VBA"))   sprintf(path, "%s/vba_next%s", RETROARCH, sufix[i]);	else
			if(has(path, "GPSP/")) sprintf(path, "%s/gpsp%s",	 RETROARCH, sufix[i]);	else

			if(has(path, "GB/"))
			{
									 sprintf(path, "%s/gambatte%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/gearboy%s",  RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/tgbdual%s",  RETROARCH, sufix[i]);
			}
			else
			if(has(path, "GBC/"))		 sprintf(path, "%s/gambatte%s", RETROARCH, sufix[i]);	  else
			if(has(path, "GEARBOY/"))  sprintf(path, "%s/gearboy%s",  RETROARCH, sufix[i]);	  else
			if(has(path, "GAMBATTE/")) sprintf(path, "%s/gambatte%s", RETROARCH, sufix[i]);	  else
			if(has(path, "TGBDUAL/"))  sprintf(path, "%s/tgbdual%s",  RETROARCH, sufix[i]);	  else

			if(has(path, "ATARI/"))
			{
									 sprintf(path, "%s/stella2014%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/stella%s",	 RETROARCH, sufix[i]);
			}
			else
			if(has(path, "FBA/"))
			{
									 sprintf(path, "%s/fb_alpha%s",	RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/fbalpha%s",	 RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/fbalpha2012%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "CPS1/")) sprintf(path, "%s/fbneo_cps12%s",		RETROARCH, sufix[i]);	else
			if(has(path, "CPS2/")) sprintf(path, "%s/fbalpha2012_cps2%s",	RETROARCH, sufix[i]);	else
			if(has(path, "FBACPS")) sprintf(path, "%s/fbalpha2012_cps2%s",	RETROARCH, sufix[i]);	else
			if(has(path, "FBANEO")) sprintf(path, "%s/fbalpha2012_neogeo%s",RETROARCH, sufix[i]);	else
			if(has(path, "FBA2012/")) sprintf(path, "%s/fbalpha2012%s", RETROARCH, sufix[i]);	else
			if(has(path, "FBALPHA/")) sprintf(path, "%s/fbalpha%s", RETROARCH, sufix[i]);	else
			if(has(path, "FBA2012/")) sprintf(path, "%s/fbalpha2012%s", RETROARCH, sufix[i]);	else
			if(has(path, "FBNEOCPS")) sprintf(path, "%s/fbneo_cps12%s",	RETROARCH, sufix[i]);	else
			if(has(path, "FBNEO/"))   sprintf(path, "%s/fbneo%s",	RETROARCH, sufix[i]);	else
			if(has(path, "NEOCD/"))   sprintf(path, "%s/neocd%s",	RETROARCH, sufix[i]);	else
			if(has(path, "NEO"))
			{
									 sprintf(path, "%s/fbneo_light%s",	RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/fbneo_neogeo%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/fbneo%s",		RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/neocd%s",		RETROARCH, sufix[i]);
			}
			else
			if(has(path, "MAME/"))
			{
									 sprintf(path, "%s/mame2003%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mame2000%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mame2003_plus%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mame2003_midway%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mame078%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "MAME078/"))  sprintf(path, "%s/mame078%s",		RETROARCH, sufix[i]);	else
			if(has(path, "MAME2000/")) sprintf(path, "%s/mame2000%s",		RETROARCH, sufix[i]);	else
			if(has(path, "MAME2003/")) sprintf(path, "%s/mame2003%s",		RETROARCH, sufix[i]);	else
			if(has(path, "MAMEPLUS/")) sprintf(path, "%s/mame2003_plus%s",	RETROARCH, sufix[i]);	else
			if(has(path, "MIDWAY/"))   sprintf(path, "%s/mame2003_midway%s", RETROARCH, sufix[i]); else

			// RetroRSX
			if(has(path, "N64/"))		sprintf(path, "%s/salsa64%s", RETROARCH, sufix[i]); else
			if(has(path, "NINTENDO64"))	sprintf(path, "%s/salsa64%s", RETROARCH, sufix[i]); else
			if(has(path, "SALSA64/"))	sprintf(path, "%s/salsa64%s", RETROARCH, sufix[i]); else
			if(has(path, "DREAMCAST/"))	sprintf(path, "%s/notdc%s",   RETROARCH, sufix[i]); else
			if(has(path, "DC/"))		sprintf(path, "%s/notdc%s",   RETROARCH, sufix[i]); else
			if(has(path, "NOTDC/"))		sprintf(path, "%s/notdc%s",   RETROARCH, sufix[i]); else
			if(has(path, "GC/"))		sprintf(path, "%s/external_harissacube%s", RETROARCH, sufix[i]); else
			if(has(path, "GAMECUBE/"))	sprintf(path, "%s/external_harissacube%s", RETROARCH, sufix[i]); else
			if(strcasestr(path, "GCISO")) sprintf(path, "%s/external_harissacube%s", RETROARCH, sufix[i]); else
			if(has(path, "PSX/"))		sprintf(path, "%s/pcsx_rearmed%s", RETROARCH, sufix[i]); else
			if(has(path, "PCSX/"))		sprintf(path, "%s/pcsx_rearmed%s", RETROARCH, sufix[i]); else
			if(strcasestr(path, "PSXISO")) sprintf(path, "%s/pcsx_rearmed%s", RETROARCH, sufix[i]); else
			//

			if(has(path, "QUAKE/"))  sprintf(path, "%s/tyrquake%s", RETROARCH, sufix[i]);	else
			if(has(path, "DOOM/"))   sprintf(path, "%s/prboom%s",	RETROARCH, sufix[i]);		else

			if(has(path, "PCE/"))
			{
									 sprintf(path, "%s/mednafen_pce_fast%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mednafen_pce%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "MPCE/")) sprintf(path, "%s/mednafen_pce%s",		RETROARCH, sufix[i]); else
			if(has(path, "PCFX/")) sprintf(path, "%s/mednafen_pcfx%s",		RETROARCH, sufix[i]); else
			if(has(path, "PCECD/"))sprintf(path, "%s/mednafen_pce_fast%s",	RETROARCH, sufix[i]); else
			if(has(path, "NGP"))   sprintf(path, "%s/mednafen_ngp%s",		RETROARCH, sufix[i]); else
			if(has(path, "VBOY/")) sprintf(path, "%s/mednafen_vb%s",		RETROARCH, sufix[i]); else
			if(has(path, "WSWAM")) sprintf(path, "%s/mednafen_wswan%s",		RETROARCH, sufix[i]); else
			if(has(path, "SGX/"))
			{
									 sprintf(path, "%s/mednafen_supergrafx%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/mednafen_pce%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "ATARI2600/"))
			{
									 sprintf(path, "%s/stella2014%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/stella%s",	  RETROARCH, sufix[i]);
			}
			else
			if(has(path, "ATARI800/"))
			{
									 sprintf(path, "%s/atari800%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/a5200%s",	RETROARCH, sufix[i]);
			}
			else
			if(has(path, "ATARI5200/"))
			{
									 sprintf(path, "%s/a5200%s",	RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/atari800%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "ATARI7800/"))sprintf(path, "%s/prosystem%s",	RETROARCH, sufix[i]);  else
			if(has(path, "HATARI/"))	sprintf(path, "%s/hatari%s",	RETROARCH, sufix[i]);  else
			if(has(path, "LYNX/"))	sprintf(path, "%s/mednafen_lynx%s",	RETROARCH, sufix[i]);  else
			if(has(path, "JAGUAR"))	sprintf(path, "%s/virtualjaguar%s", RETROARCH, sufix[i]);  else
			if(has(path, "STELLA2014"))
			{
									 sprintf(path, "%s/stella2014%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/stella%s",	  RETROARCH, sufix[i]);
			}
			else
			if(has(path, "STELLA"))
			{
									 sprintf(path, "%s/stella%s",	  RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/stella2014%s", RETROARCH, sufix[i]);
			}
			else
			if(has(path, "AMIGA/"))	sprintf(path, "%s/puae%s",		RETROARCH, sufix[i]);	else
			if(has(path, "CD32/"))	sprintf(path, "%s/puae%s",		RETROARCH, sufix[i]);	else
			if(has(path, "VICE/"))	sprintf(path, "%s/vice_x64%s",	RETROARCH, sufix[i]);	else
			if(has(path, "X64/"))	sprintf(path, "%s/vice_x64%s",  RETROARCH, sufix[i]);	else
			if(has(path, "X64SC/"))	sprintf(path, "%s/vice_x64sc%s",  RETROARCH, sufix[i]);	else
			if(has(path, "X64DTV/"))sprintf(path, "%s/vice_x64dtv%s", RETROARCH, sufix[i]);	else
			if(has(path, "X128/"))	sprintf(path, "%s/vice_x128%s",   RETROARCH, sufix[i]);	else
			if(has(path, "XPET/"))	sprintf(path, "%s/vice_xpet%s",   RETROARCH, sufix[i]);	else
			if(has(path, "XVIC/"))	sprintf(path, "%s/vice_xvic%s",   RETROARCH, sufix[i]);	else
			if(has(path, "XCBM2/"))	sprintf(path, "%s/vice_xcbm2%s",  RETROARCH, sufix[i]);	else
			if(has(path, "XCBM5"))	sprintf(path, "%s/vice_xcbm5x0%s",RETROARCH, sufix[i]);	else
			if(has(path, "XPLUS4/"))sprintf(path, "%s/vice_xplus4%s", RETROARCH, sufix[i]);	else
			if(has(path, "XSCPU64/")) sprintf(path, "%s/vice_xscpu64%s", RETROARCH, sufix[i]);	else
			if(has(path, "XCBM25X0/"))sprintf(path, "%s/vice_xcbm5x0%s", RETROARCH, sufix[i]);	else

			if(has(path, "COLECO")) // COLECO / COLECOVISION
			{
									 sprintf(path, "%s/gearcoleco%s",RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/bluemsx%s",	 RETROARCH, sufix[i]);
			}
			else
			if(has(path, "FMSX/"))
			{
									 sprintf(path, "%s/fmsx%s",		RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/bluemsx%s",	RETROARCH, sufix[i]);
			}
			else
			if(has(path, "BMSX/"))	 sprintf(path, "%s/bluemsx%s",	RETROARCH, sufix[i]);	else
			if(has(path, "MSX/"))	 sprintf(path, "%s/bluemsx%s",	RETROARCH, sufix[i]);	else
			if(has(path, "MSX2/"))	 sprintf(path, "%s/bluemsx%s",	RETROARCH, sufix[i]);	else
			if(has(path, "SG1000/")) sprintf(path, "%s/bluemsx%s",	RETROARCH, sufix[i]);	else
			if(has(path, "BLUEMSX/"))sprintf(path, "%s/bluemsx%s",	RETROARCH, sufix[i]);	else

			if(has(path, "ZX81/"))	 sprintf(path, "%s/81%s",		RETROARCH, sufix[i]);	else
			if(has(path, "FUSE/"))	 sprintf(path, "%s/fuse%s",		RETROARCH, sufix[i]);	else
			if(has(path, "GW/"))	 sprintf(path, "%s/gw%s",		RETROARCH, sufix[i]);	else
			if(has(path, "O2EM"))	 sprintf(path, "%s/o2em%s",		RETROARCH, sufix[i]);	else
			if(has(path, "HANDY"))	 sprintf(path, "%s/handy%s",	RETROARCH, sufix[i]);	else
			if(has(path, "NXENGINE"))sprintf(path, "%s/nxengine%s",	RETROARCH, sufix[i]);	else
			if(has(path, "DOSBOX/"))
			{
									 sprintf(path, "%s/dosbox_svn%s", RETROARCH, sufix[i]);
				if(not_exists(path)) sprintf(path, "%s/dosbox%s",	  RETROARCH, sufix[i]);
			}
			else
			if(has(path, "DOS")) sprintf(path, "%s/dosbox_svn%s", RETROARCH, sufix[i]); else

			if(has(path, "2048/"))	sprintf(path, "%s/2048%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "CANNONBALL/")) sprintf(path, "%s/cannonball%s", RETROARCH, sufix[i]);	else
			if(has(path, "CAP32/"))	sprintf(path, "%s/cap32%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "DESMUME"))sprintf(path, "%s/desmume2015%s",RETROARCH, sufix[i]);  else
			if(has(path, "DS/"))    sprintf(path, "%s/desmume2015%s",RETROARCH, sufix[i]);  else
			if(has(path, "GME/"))	sprintf(path, "%s/gme%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "JAVAME"))	sprintf(path, "%s/squirreljme%s",RETROARCH, sufix[i]);	else
			if(has(path, "JME"))	sprintf(path, "%s/squirreljme%s",RETROARCH, sufix[i]);	else
			if(has(path, "JUMP"))	sprintf(path, "%s/jumpnbump%s",  RETROARCH, sufix[i]);	else
			if(has(path, "INTV/"))	sprintf(path, "%s/freeintv%s",   RETROARCH, sufix[i]);	else
			if(has(path, "MU/"))	sprintf(path, "%s/mu%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "PALM/"))	sprintf(path, "%s/mu%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "POKEMINI/"))sprintf(path, "%s/pokemini%s", RETROARCH, sufix[i]);	else
			if(has(path, "SCUMMVM/"))sprintf(path, "%s/scummvm%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "SQUIRREL"))sprintf(path, "%s/squirreljme%s",RETROARCH, sufix[i]);	else
			if(has(path, "THEODORE/"))sprintf(path, "%s/theodore%s", RETROARCH, sufix[i]);	else
			if(has(path, "VECX/"))	sprintf(path, "%s/vecx%s",		 RETROARCH, sufix[i]);	else

			// Cores formerly included in RetroArch but not supported on PS3
			if(has(path, "BK/"))		sprintf(path, "%s/bk%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "BOMBER"))		sprintf(path, "%s/mrboom%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "MRBOOM/"))	sprintf(path, "%s/mrboom%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "ECWOLF/"))	sprintf(path, "%s/ecwolf%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "FREECHAF/"))	sprintf(path, "%s/freechaf%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "LUA/"))		sprintf(path, "%s/lutro%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "NEKOP2/"))	sprintf(path, "%s/nekop2%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "NP2KAI/"))	sprintf(path, "%s/np2kai%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "QUAKE2/"))	sprintf(path, "%s/vitaquake2%s", RETROARCH, sufix[i]);	else
			if(has(path, "QUASI88/"))	sprintf(path, "%s/quasi88%s",	 RETROARCH, sufix[i]);	else
			if(has(path, "TEST/"))		sprintf(path, "%s/test%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "UZEM/"))		sprintf(path, "%s/uzem%s",		 RETROARCH, sufix[i]);	else
			if(has(path, "X1/"))		sprintf(path, "%s/x1%s",		 RETROARCH, sufix[i]);	else
			{
				char extension[8]; int plen = strlen(path);
				if(plen > 4)
				{
					sprintf(extension, "%s", path + plen - 4);
					if(extension[1] == '.') {extension[0] = '.', extension[1] = extension[2], extension[2] = extension[3], extension[3] = 0;}
					if(extension[2] == '.') {extension[0] = '.', extension[1] = extension[3], extension[2] = extension[3] = 0;}

					// RetroRSX
					if(strcasestr(".Z64|.N64|.V64", extension))
					{
						sprintf(path, "%s/salsa64%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".CUE|.IMG|.MDF|.PBP|.TOC|.CBN|.M3U|.CCD|.ISO", extension))
					{
						sprintf(path, "%s/pcsx_rearmed%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".GDI|.CDI|.MDS|.ELF", extension))
					{
						sprintf(path, "%s/notdc%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".GCM|.CISO", extension))
					{
						sprintf(path, "%s/external_harissacube%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".CHD", extension))
					{
						if( strcasestr(path, "PSX") || strcasestr(path, "PS1") || strcasestr(path, "PSONE") ||
							strcasestr(path, "SLUS") || strcasestr(path, "SCUS") || strcasestr(path, "SPUS") ||
							strcasestr(path, "SLES") || strcasestr(path, "SCES") || strcasestr(path, "SLED") || strcasestr(path, "SCED") ||
							strcasestr(path, "SLPS") || strcasestr(path, "SLPM") || strcasestr(path, "SCPS") || strcasestr(path, "SCPM") ||
							strcasestr(path, "SLKA") || strcasestr(path, "SIPS") || strcasestr(path, "ESPM") || strcasestr(path, "SCZS") ||
							strcasestr(path, "PAPX") || strcasestr(path, "PBPX") || strcasestr(path, "PCPX") || strcasestr(path, "PDPX") ||
							strcasestr(path, "PEPX") || strcasestr(path, "PTPX") || strcasestr(path, "PUPX") || strcasestr(path, "PCPD") )
							sprintf(path, "%s/pcsx_rearmed%s", RETROARCH, sufix[i]);
						else
							sprintf(path, "%s/neocd%s", RETROARCH, sufix[i]);
					}
					else
					// RetroArch
					if(strcasestr(".SMC|.SWC|.FIG|.SFC|.ZIP|.GD3|.GD7|.DX2|.BSX", extension))
					{
											 sprintf(path, "%s/snes9x2010%s",	  RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/snes9x_next%s",	 RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/snes9x2005_plus%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/snes9x2005%s",	  RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/snes9x%s",		  RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/mednafen_snes%s",   RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".NES|.UNIF|.FDS|.UNF", extension))
					{
											 sprintf(path, "%s/fceumm%s",   RETROARCH, sufix[i]); // Nintendo - NES / Famicom (FCEUmm)
						if(not_exists(path)) sprintf(path, "%s/nestopia%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/quicknes%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".MD|.MDX|.SMD|.GEN|.SMS|.GG|.SG|.BIN|.32X|.68K", extension))
					{
											 sprintf(path, "%s/genesis_plus_gx_wide%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/genesis_plus_gx%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/picodrive%s",	   RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".GBA", extension))
					{
											 sprintf(path, "%s/mgba%s",	 RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/vba_next%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/gpsp%s",	 RETROARCH, sufix[i]);
					}
					if(strcasestr(".JAR", extension))
					{
						sprintf(path, "%s/squirreljme%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".GB|.GBC|.DMG", extension))
					{
											 sprintf(path, "%s/gambatte%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/gearboy%s",  RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/tgbdual%s",  RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".DSK|.SNA|.TAP|.CDT|.VOC", extension))
					{
						sprintf(path,"%s/cap32%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".PRC|.PQA|.IMG", extension))
					{
						sprintf(path,"%s/mu%s", RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".ROM|.RI|.MX1|.MX2|.COL|.SC", extension))
					{
											 sprintf(path, "%s/bluemsx%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/fmsx%s",	RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".PCE", extension))
					{
											 sprintf(path, "%s/mednafen_pce_fast%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/mednafen_pce%s",	  RETROARCH, sufix[i]);
					}
					if(strcasestr(".A26", extension))
					{
											 sprintf(path, "%s/stella2014%s", RETROARCH, sufix[i]);
						if(not_exists(path)) sprintf(path, "%s/stella%s",	 RETROARCH, sufix[i]);
					}
					else
					if(strcasestr(".WL6|.N3D|.SOD|.SDM|.WL1|.PK3", extension)) sprintf(path, "%s/ecwolf%s",			RETROARCH, sufix[i]);	else
					if(strcasestr(".UZE", extension))		sprintf(path, "%s/uzem%s",			RETROARCH, sufix[i]);	else
					if(strcasestr(".7z", extension))		sprintf(path, "%s/fbneo%s",			RETROARCH, sufix[i]);	else // Arcade (FinalBurn Neo)
					if(strcasestr(".XFD|.ATR|.ATX|.CDM|.CAS|.A52|.XEX", extension)) sprintf(path, "%s/atari800%s", RETROARCH, sufix[i]); else
					if(strcasestr(".A78", extension))		sprintf(path, "%s/prosystem%s",		RETROARCH, sufix[i]);	else
					if(strcasestr(".PAK", extension))		sprintf(path, "%s/tyrquake%s",		RETROARCH, sufix[i]);	else
					if(strcasestr(".WAD|.IWAD", extension))	sprintf(path, "%s/prboom%s",		RETROARCH, sufix[i]);	else
					if(strcasestr(".NGP|.NGC", extension))	sprintf(path, "%s/mednafen_ngp%s",  RETROARCH, sufix[i]);	else
					if(strcasestr(".VB|.VBOY", extension))	sprintf(path, "%s/mednafen_vb%s",	RETROARCH, sufix[i]);	else
					if(strcasestr(".WS|.WSC", extension))	sprintf(path, "%s/mednafen_wswan%s",RETROARCH, sufix[i]);	else
					if(strcasestr(".MGW", extension))		sprintf(path, "%s/gw%s",			RETROARCH, sufix[i]);	else
					if(strcasestr(".J64|.JAG|.ABS|.COF", extension)) sprintf(path, "%s/virtualjaguar%s", RETROARCH, sufix[i]); else
					if(strcasestr(".LNX", extension))		sprintf(path, "%s/handy%s",		RETROARCH, sufix[i]);		else
					if(strcasestr(".VEC", extension))		sprintf(path, "%s/vecx%s",		RETROARCH, sufix[i]);		else
					if(strcasestr(".EXE", extension))		sprintf(path, "%s/nxengine%s",	RETROARCH, sufix[i]);		else
					if(strcasestr(".ADF|.DMS|.FDI|.IPF|.UAE", extension)) sprintf(path, "%s/puae%s", RETROARCH, sufix[i]); else
					if(strcasestr(".D64|.D71|.D80|.D81|.D82|.G64||.G41|.X64|.T64|.TAP|.PRG|.P00|.CRT|.D6Z|.D7Z|.D8Z|.G6Z|.G4Z|.X6Z", extension)) sprintf(path, "%s/vice_x64%s", RETROARCH, sufix[i]); else
					if(strcasestr(".P|.TZX|.T81", extension))sprintf(path, "%s/81%s",		RETROARCH, sufix[i]);		else
					if(strcasestr(".LUTRO|.LUA", extension)) sprintf(path, "%s/lutro%s",	RETROARCH, sufix[i]);		else
					if(strcasestr(".CHF", extension))		 sprintf(path, "%s/freechaf%s", RETROARCH, sufix[i]);		else // Fairchild ChannelF (FreeChaF)
					if(strcasestr(VIDEO_EXTENSIONS, extension)) {sprintf(path, "%s", SHOWTIME); break;} else
					if(strcasestr(AUDIO_EXTENSIONS, extension)) {sprintf(path, "%s", SHOWTIME); break;}
				}
			}
			if(file_exists(path)) break;
		}

		if(not_exists(path)) *param = 0;
	}

exec:

	if(*param)
	{
		char* launchargv[2];
		memset(launchargv, 0, sizeof(launchargv));

		p = strstr(param, "\n"); if(p) *p = 0;
		p = strstr(param, "\r"); if(p) *p = 0;

		launchargv[0] = (char*)malloc(strlen(param) + 1); strcpy(launchargv[0], param);
		launchargv[1] = NULL;

		sysProcessExitSpawn2((const char*)path, (char const**)launchargv, NULL, NULL, 0, 3071, SYS_PROCESS_SPAWN_STACK_SIZE_1M);
	}
	else
		sysProcessExitSpawn2((const char*)path, NULL, NULL, NULL, 0, 1001, SYS_PROCESS_SPAWN_STACK_SIZE_1M);

	return 0;
}

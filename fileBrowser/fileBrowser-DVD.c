/**
 * Wii64 - fileBrowser-DVD.c
 * Copyright (C) 2007, 2008, 2009, 2013 emu_kidid
 * 
 * fileBrowser module for ISO9660 DVD Discs
 *
 * Wii64 homepage: http://www.emulatemii.com
 * email address:  emukidid@gmail.com
 *
 *
 * This program is free software; you can redistribute it and/
 * or modify it under the terms of the GNU General Public Li-
 * cence as published by the Free Software Foundation; either
 * version 2 of the Licence, or any later version.
 *
 * This program is distributed in the hope that it will be use-
 * ful, but WITHOUT ANY WARRANTY; without even the implied war-
 * ranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public Licence for more details.
 *
**/


#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <malloc.h>
#include <ogc/dvd.h>
#include <ogc/machine/processor.h>
#include "fileBrowser.h"
#include "gc_dvd.h"

/* DVD Globals */
int dvd_init = 0;

#define ZELDA_OOT_NAME  "Zelda - Ocarina of Time.z64"
#define ZELDA_MQ_NAME   "Zelda - Ocarina of Time Master Quest.z64"
#define ZELDA_MM_NAME   "Zelda - Majoras Mask.z64"

fileBrowser_file topLevel_DVD =
	{ "\\", // file name
	  0ULL,      // discoffset (u64)
	  0,         // offset
	  0,         // size
	  FILE_BROWSER_ATTR_DIR
	};


/* ---- GameCube-native disc (FST) support ----
 * Retail-style GC discs carry no ISO9660 volume; files live in the disc's
 * File System Table. This lets test discs (and homebrew discs built with
 * a plain GC FST) be browsed and autobooted. ISO9660 discs are untouched. */
static unsigned char* dvd_fst = NULL;
static unsigned int   dvd_fst_count = 0;

static int dvd_is_iso9660(void){
	unsigned char* b = memalign(32, 2048);
	int ok = 0;
	if(b){
		if(DVD_Read(b, 16*2048, 32) > 0 && !memcmp(b+1, "CD001", 5)) ok = 1;
		free(b);
	}
	return ok;
}

int fileBrowser_DVD_fstLoad(void){
	if(dvd_fst) return dvd_fst_count;
	unsigned int* hdr = memalign(32, 0x440);
	if(!hdr) return 0;
	if(DVD_Read(hdr, 0, 0x440) < 0){ free(hdr); return 0; }
	unsigned int fst_off = hdr[0x424/4], fst_size = hdr[0x428/4];
	free(hdr);
	if(!fst_off || fst_size < 12 || fst_size > 0x100000) return 0;
	unsigned char* f = memalign(32, (fst_size + 31) & ~31);
	if(!f) return 0;
	if(DVD_Read(f, fst_off, (fst_size + 31) & ~31) < 0){ free(f); return 0; }
	unsigned int n = ((unsigned int*)f)[2];
	if(n < 1 || n*12 > fst_size){ free(f); return 0; }
	dvd_fst = f;
	dvd_fst_count = n;
	return n;
}

/* Find a root-level or nested file by (case-insensitive) name. */
int fileBrowser_DVD_fstFind(const char* name, fileBrowser_file* out){
	unsigned int i, n = fileBrowser_DVD_fstLoad();
	const char* names = (const char*)dvd_fst + n*12;
	for(i = 1; i < n; i++){
		unsigned int* e = (unsigned int*)(dvd_fst + i*12);
		if(e[0] >> 24) continue; // directory
		if(!strcasecmp(names + (e[0] & 0xFFFFFF), name)){
			memset(out, 0, sizeof(*out));
			strncpy(out->name, name, sizeof(out->name)-1);
			out->discoffset = e[1];
			out->size = e[2];
			return 0;
		}
	}
	return -1;
}

/* First ROM-looking (.z64/.n64/.v64) file on the disc, whatever its name. */
int fileBrowser_DVD_fstFirstRom(fileBrowser_file* out){
	unsigned int i, n = fileBrowser_DVD_fstLoad();
	const char* names = (const char*)dvd_fst + n*12;
	for(i = 1; i < n; i++){
		unsigned int* e = (unsigned int*)(dvd_fst + i*12);
		const char* nm = names + (e[0] & 0xFFFFFF);
		unsigned int l = strlen(nm);
		if(e[0] >> 24) continue;
		if(l < 5 || (strcasecmp(nm+l-4, ".z64") && strcasecmp(nm+l-4, ".v64") && strcasecmp(nm+l-4, ".n64"))) continue;
		memset(out, 0, sizeof(*out));
		strncpy(out->name, nm, sizeof(out->name)-1);
		out->discoffset = e[1];
		out->size = e[2];
		return 0;
	}
	return -1;
}

/* Read a small file (<= max-1 bytes) into buf, NUL terminated. Returns length or -1. */
int fileBrowser_DVD_fstReadText(const char* name, char* buf, unsigned int max){
	fileBrowser_file f;
	if(fileBrowser_DVD_fstFind(name, &f)) return -1;
	unsigned int len = f.size < max-1 ? f.size : max-1;
	if(DVD_Read(buf, f.discoffset, len) < 0) return -1;
	buf[len] = 0;
	return len;
}

static int fileBrowser_DVD_readFstDir(fileBrowser_file** dir){
	unsigned int i, k = 0, n = fileBrowser_DVD_fstLoad();
	if(!n) return FILE_BROWSER_ERROR;
	const char* names = (const char*)dvd_fst + n*12;
	*dir = malloc(n * sizeof(fileBrowser_file));
	for(i = 1; i < n; i++){
		unsigned int* e = (unsigned int*)(dvd_fst + i*12);
		const char* nm = names + (e[0] & 0xFFFFFF);
		unsigned int l = strlen(nm);
		if(e[0] >> 24) continue;
		if(l < 4 || (strcasecmp(nm+l-4, ".z64") && strcasecmp(nm+l-4, ".v64") &&
		             strcasecmp(nm+l-4, ".n64"))) continue;
		memset(&(*dir)[k], 0, sizeof(fileBrowser_file));
		strncpy((*dir)[k].name, nm, FILE_BROWSER_MAX_PATH_LEN-1);
		(*dir)[k].discoffset = e[1];
		(*dir)[k].size = e[2];
		k++;
	}
	return k ? (int)k : FILE_BROWSER_ERROR;
}

static int num_entries = 0;
int fileBrowser_DVD_readDir(fileBrowser_file* ffile, fileBrowser_file** dir, int recursive, int n64only){	
	
	if(dvd_get_error() || !dvd_init) { //if some error
		int ret = init_dvd();
		if(ret) {    //try init
			return ret; //fail
		}
		dvd_init = 1;
	}

	if (!memcmp((void*)0x80000000, "D43", 3)) { //OoT+MQ bonus disc support.
		num_entries = 2;
		*dir = malloc( num_entries * sizeof(fileBrowser_file) );
		strcpy( (*dir)[0].name, ZELDA_OOT_NAME);
		(*dir)[0].offset = 0;
		(*dir)[0].size   = 0x2000000;
		(*dir)[0].attr	 = 0;
		strcpy( (*dir)[1].name, ZELDA_MQ_NAME);
		(*dir)[1].offset = 0;
		(*dir)[1].size   = 0x2000000;
		(*dir)[1].attr	 = 0;
		
		switch(((char*)0x80000000)[3]) {
			case 'U':
				(*dir)[0].discoffset = 0x54FBEEF4ULL;
				(*dir)[1].discoffset = 0x52CCC5FCULL;
			break;
			case 'P':
				(*dir)[0].discoffset = 0x52CCA240ULL;
				(*dir)[1].discoffset = 0x54FBCB38ULL;
			break;
			case 'E':
				(*dir)[0].discoffset = 0x550569D8ULL;
				(*dir)[1].discoffset = 0x52FBC1E0ULL;
			break;
		}
		return num_entries;
	}
	else if (!memcmp((void*)0x80000000, "PZLP01", 6)) { //Zelda Collectors disc support.
		num_entries = 2;
		*dir = malloc( num_entries * sizeof(fileBrowser_file) );
		strcpy( (*dir)[0].name, ZELDA_OOT_NAME);
		(*dir)[0].discoffset = 0x3B9D1FC0ULL;
		(*dir)[0].offset = 0;
		(*dir)[0].size   = 0x2000000;
		(*dir)[0].attr	 = 0;
		strcpy( (*dir)[1].name, ZELDA_MM_NAME);
		(*dir)[1].discoffset = 0x0C4E1FC0ULL;
		(*dir)[1].offset = 0;
		(*dir)[1].size   = 0x2000000;
		(*dir)[1].attr	 = 0;
		return num_entries;
	}

	if(!dvd_is_iso9660())
		return fileBrowser_DVD_readFstDir(dir);

	file_entry *DVDToc = NULL;

	// Call the corresponding DVD function
	int dvd_entries = dvd_read_directoryentries(ffile->discoffset,ffile->size, &DVDToc);

	// If it was not successful, just return the error
	if(dvd_entries <= 0) return FILE_BROWSER_ERROR;

	// Temp entry
	fileBrowser_file *direntry = malloc(sizeof(fileBrowser_file));
	// Convert the DVD "file" data to fileBrowser_files
	int i;
	for(i = 0; i < dvd_entries; ++i) {
		// Create a temporary entry for this directory entry.
		memset(direntry, 0, sizeof(fileBrowser_file));
		strcpy(direntry->name, DVDToc[i].name );
		direntry->discoffset = (uint64_t)(((uint64_t)DVDToc[i].sector)*2048);
		direntry->offset = 0;
		direntry->size   = DVDToc[i].size;
		direntry->attr	 = (DVDToc[i].flags == 2) ? FILE_BROWSER_ATTR_DIR : 0;
		if(direntry->name[strlen(direntry->name)-1] == '/' )
			direntry->name[strlen(direntry->name)-1] = 0;	//get rid of trailing '/'
		
		// If recursive, search all directories
		if(recursive && (direntry->attr == FILE_BROWSER_ATTR_DIR)) {
			if((strlen(&direntry->name[0]) == 0) || direntry->name[0] == '.') continue;	// hide/do not browse these directories.
			//print_gecko("Entering directory: %s\r\n", direntry->name);
			fileBrowser_DVD_readDir(direntry, dir, recursive, n64only);
		}
		else {
			if(*dir == NULL) {
				*dir = malloc(sizeof(fileBrowser_file));
				num_entries = 0;
			}
			else {
				//print_gecko("Size of *dir = %i\r\n", num_entries);
				*dir = realloc( *dir, ((num_entries)+1) * sizeof(fileBrowser_file) ); 
			}
			if(n64only) {
				if(!(strcasecmp(direntry->name,".v64") || strcasecmp(direntry->name,".z64") ||
					 strcasecmp(direntry->name,".n64") || strcasecmp(direntry->name,".bin")))
					continue;
			}
			
			memcpy(&(*dir)[num_entries], direntry, sizeof(fileBrowser_file));
			//print_gecko("Adding file: %s\r\n", (*dir)[num_entries].name);
			num_entries++;
		}
	}
	if(direntry) 
		free(direntry);
	if(DVDToc)
		free(DVDToc);

	if(strlen((*dir)[0].name) == 0)
		strcpy( (*dir)[0].name, ".." );

	return num_entries;
}

int fileBrowser_DVD_seekFile(fileBrowser_file* file, unsigned int where, unsigned int type){
	if(type == FILE_BROWSER_SEEK_SET) file->offset = where;
	else if(type == FILE_BROWSER_SEEK_CUR) file->offset += where;
	else file->offset = file->size + where;
	return 0;
}

int fileBrowser_DVD_readFile(fileBrowser_file* file, void* buffer, unsigned int length){
	int bytesread = DVD_Read(buffer,file->discoffset+file->offset,length);
	if(bytesread > 0)
		file->offset += bytesread;
	return bytesread;
}

int fileBrowser_DVD_init(fileBrowser_file* file){
	return 0;
}

int fileBrowser_DVD_deinit(fileBrowser_file* file) {
	return 0;
}


#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <winver.h>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "version.lib")

/* No CoreFoundation headers in this build. Values are from CFString.h,
   CFNumber.h, and the Apple device notification callback. */
#ifndef kCFStringEncodingUTF8
#define kCFStringEncodingUTF8 0x08000100
#endif
#define kCFNumberSInt32Type    3
#define kCFNumberSInt64Type    4
#define kCFNumberFloat64Type   6
#define kCFNumberIntType       9
#define kCFNumberLongLongType  11
#define ADNCI_MSG_CONNECTED 1
#define ADNCI_MSG_DISCONNECTED 2
/* Total Commander missing timestamp: high dword all ones, low all ones
   except the bottom bit. A high dword of FT_NO_TIME_HIGH alone means
   "no time" in the copy paths. apple_photos.h repeats these two. */
#define FT_NO_TIME_HIGH 0xFFFFFFFF
#define FT_NO_TIME_LOW  0xFFFFFFFE

#include "apple_md.h"
#include "apple_photos.h"
#include "connectionsettings.h"
#include "cunicode.h"
#include "fsplugin.h"
#include "keep_file.h"

typedef void* CFTypeRef;
typedef void* CFStringRef;
typedef void* CFAllocatorRef;
typedef unsigned long CFIndex;
typedef unsigned int CFStringEncoding;
typedef int mach_error_t;
typedef unsigned int afc_error_t;
typedef unsigned long long afc_file_ref;
typedef void* am_device;
typedef void* afc_connection;
typedef void* afc_directory;
typedef void* afc_dictionary;

struct am_device_notification_callback_info {
	am_device dev;
	unsigned int msg;
};

typedef void (*am_device_notification_callback)(am_device_notification_callback_info*, void*);

typedef void* CFDataRef;
typedef void* CFDictionaryRef;
typedef void* CFArrayRef;
typedef void* CFBooleanRef;
typedef unsigned long CFTypeID;
typedef unsigned long CFOptionFlags;

typedef CFStringRef (*t_CFStringCreateWithCString)(CFAllocatorRef, const char*, CFStringEncoding);
typedef unsigned char (*t_CFStringGetCString)(CFStringRef, char*, CFIndex, CFStringEncoding);
typedef void (*t_CFRelease)(CFTypeRef);
typedef CFTypeID (*t_CFGetTypeID)(CFTypeRef);
typedef CFTypeID (*t_CFStringGetTypeID)(void);
typedef CFTypeID (*t_CFArrayGetTypeID)(void);
typedef CFTypeID (*t_CFDictionaryGetTypeID)(void);
typedef CFTypeID (*t_CFBooleanGetTypeID)(void);
typedef CFIndex (*t_CFArrayGetCount)(CFArrayRef);
typedef CFTypeRef (*t_CFArrayGetValueAtIndex)(CFArrayRef, CFIndex);
typedef CFTypeRef (*t_CFDictionaryGetValue)(CFDictionaryRef, CFTypeRef);
typedef unsigned char (*t_CFBooleanGetValue)(CFBooleanRef);
typedef CFDataRef (*t_CFDataCreate)(CFAllocatorRef, const unsigned char*, CFIndex);
typedef const unsigned char* (*t_CFDataGetBytePtr)(CFDataRef);
typedef CFIndex (*t_CFDataGetLength)(CFDataRef);
typedef CFTypeRef (*t_CFPropertyListCreateWithData)(CFAllocatorRef, CFDataRef, CFOptionFlags, unsigned long*, void**);
typedef CFDataRef (*t_CFPropertyListCreateData)(CFAllocatorRef, CFTypeRef, unsigned long, unsigned long, void**);
typedef void* CFMutableDictionaryRef;
typedef CFMutableDictionaryRef (*t_CFDictionaryCreateMutable)(CFAllocatorRef, CFIndex, const void*, const void*);
typedef void (*t_CFDictionarySetValue)(CFMutableDictionaryRef, const void*, const void*);
typedef CFIndex (*t_CFDictionaryGetCount)(CFDictionaryRef);
typedef void (*t_CFDictionaryGetKeysAndValues)(CFDictionaryRef, const void**, const void**);
typedef CFTypeID (*t_CFNumberGetTypeID)(void);
typedef unsigned char (*t_CFNumberGetValue)(void*, int, void*);
typedef void* CFRunLoopRef;
typedef CFRunLoopRef (*t_CFRunLoopGetCurrent)(void);
typedef void (*t_CFRunLoopRun)(void);
typedef void (*t_CFRunLoopStop)(CFRunLoopRef);
typedef mach_error_t (*t_AMDeviceNotificationSubscribe)(am_device_notification_callback, unsigned, unsigned, void*, void**);
typedef mach_error_t (*t_AMDeviceNotificationUnsubscribe)(void*);
typedef mach_error_t (*t_AMDeviceConnect)(am_device);
typedef mach_error_t (*t_AMDeviceDisconnect)(am_device);
typedef int (*t_AMDeviceIsPaired)(am_device);
typedef mach_error_t (*t_AMDeviceValidatePairing)(am_device);
typedef mach_error_t (*t_AMDeviceStartSession)(am_device);
typedef mach_error_t (*t_AMDeviceStopSession)(am_device);
typedef CFStringRef (*t_AMDeviceCopyValue)(am_device, CFStringRef, CFStringRef);
typedef mach_error_t (*t_AMDeviceStartService)(am_device, CFStringRef, int*, void*);
typedef mach_error_t (*t_AMDeviceSecureStartService)(am_device, CFStringRef, void*, void**);
typedef mach_error_t (*t_AMDeviceStartHouseArrestService)(am_device, CFStringRef, void*, int*, void*);
typedef mach_error_t (*t_AMDeviceCreateHouseArrestService)(am_device, CFStringRef, void*, afc_connection*);
typedef int (*t_AMDServiceConnectionGetSocket)(void*);
typedef int (*t_AMDServiceConnectionSend)(void*, const void*, size_t);
typedef int (*t_AMDServiceConnectionReceive)(void*, void*, size_t);
typedef void* (*t_AMDServiceConnectionGetSecureIOContext)(void*);
typedef void (*t_AMDServiceConnectionInvalidate)(void*);
typedef int (*t_AFCConnectionSetSecureContext)(afc_connection, void*);
typedef afc_error_t (*t_AFCConnectionOpen)(void*, unsigned, afc_connection*);
typedef afc_error_t (*t_AFCConnectionClose)(afc_connection);
typedef afc_error_t (*t_AFCDirectoryOpen)(afc_connection, const char*, afc_directory*);
typedef afc_error_t (*t_AFCDirectoryRead)(afc_connection, afc_directory, char**);
typedef afc_error_t (*t_AFCDirectoryClose)(afc_connection, afc_directory);
typedef afc_error_t (*t_AFCFileInfoOpen)(afc_connection, const char*, afc_dictionary*);
typedef afc_error_t (*t_AFCKeyValueRead)(afc_dictionary, char**, char**);
typedef afc_error_t (*t_AFCKeyValueClose)(afc_dictionary);
typedef afc_error_t (*t_AFCFileRefOpen)(afc_connection, const char*, unsigned long long, afc_file_ref*);
typedef afc_error_t (*t_AFCFileRefRead)(afc_connection, afc_file_ref, void*, size_t*);
typedef afc_error_t (*t_AFCFileRefWrite)(afc_connection, afc_file_ref, const void*, size_t);
typedef afc_error_t (*t_AFCFileRefClose)(afc_connection, afc_file_ref);
typedef afc_error_t (*t_AFCRemovePath)(afc_connection, const char*);
typedef afc_error_t (*t_AFCRenamePath)(afc_connection, const char*, const char*);
typedef afc_error_t (*t_AFCDirectoryCreate)(afc_connection, const char*);
typedef afc_error_t (*t_AFCDeviceInfoOpen)(afc_connection, afc_dictionary*);

static t_CFStringCreateWithCString pCFStringCreateWithCString;
static t_CFStringGetCString pCFStringGetCString;
static t_CFRelease pCFRelease;
static t_CFGetTypeID pCFGetTypeID;
static t_CFStringGetTypeID pCFStringGetTypeID;
static t_CFArrayGetTypeID pCFArrayGetTypeID;
static t_CFDictionaryGetTypeID pCFDictionaryGetTypeID;
static t_CFBooleanGetTypeID pCFBooleanGetTypeID;
static t_CFArrayGetCount pCFArrayGetCount;
static t_CFArrayGetValueAtIndex pCFArrayGetValueAtIndex;
static t_CFDictionaryGetValue pCFDictionaryGetValue;
static t_CFBooleanGetValue pCFBooleanGetValue;
static t_CFDataCreate pCFDataCreate;
static t_CFDataGetBytePtr pCFDataGetBytePtr;
static t_CFDataGetLength pCFDataGetLength;
static t_CFPropertyListCreateWithData pCFPropertyListCreateWithData;
static t_CFPropertyListCreateData pCFPropertyListCreateData;
static t_CFDictionaryCreateMutable pCFDictionaryCreateMutable;
static t_CFDictionarySetValue pCFDictionarySetValue;
static t_CFDictionaryGetCount pCFDictionaryGetCount;
static t_CFDictionaryGetKeysAndValues pCFDictionaryGetKeysAndValues;
static t_CFNumberGetTypeID pCFNumberGetTypeID;
static t_CFNumberGetValue pCFNumberGetValue;
static const void* g_cfKeyCb;
static const void* g_cfValCb;
static t_CFRunLoopGetCurrent pCFRunLoopGetCurrent;
static t_CFRunLoopRun pCFRunLoopRun;
static t_CFRunLoopStop pCFRunLoopStop;
static t_AMDeviceNotificationSubscribe pAMDeviceNotificationSubscribe;
static t_AMDeviceNotificationUnsubscribe pAMDeviceNotificationUnsubscribe;
static t_AMDeviceConnect pAMDeviceConnect;
static t_AMDeviceDisconnect pAMDeviceDisconnect;
static t_AMDeviceIsPaired pAMDeviceIsPaired;
static t_AMDeviceValidatePairing pAMDeviceValidatePairing;
static t_AMDeviceStartSession pAMDeviceStartSession;
static t_AMDeviceStopSession pAMDeviceStopSession;
static t_AMDeviceCopyValue pAMDeviceCopyValue;
static t_AMDeviceStartService pAMDeviceStartService;
static t_AMDeviceSecureStartService pAMDeviceSecureStartService;
static t_AMDeviceStartHouseArrestService pAMDeviceStartHouseArrestService;
static t_AMDeviceCreateHouseArrestService pAMDeviceCreateHouseArrestService;
static t_AMDServiceConnectionGetSocket pAMDServiceConnectionGetSocket;
static t_AMDServiceConnectionSend pAMDServiceConnectionSend;
static t_AMDServiceConnectionReceive pAMDServiceConnectionReceive;
static t_AMDServiceConnectionGetSecureIOContext pAMDServiceConnectionGetSecureIOContext;
static t_AMDServiceConnectionInvalidate pAMDServiceConnectionInvalidate;
static t_AFCConnectionSetSecureContext pAFCConnectionSetSecureContext;
static t_AFCConnectionOpen pAFCConnectionOpen;
static t_AFCConnectionClose pAFCConnectionClose;
static t_AFCDirectoryOpen pAFCDirectoryOpen;
static t_AFCDirectoryRead pAFCDirectoryRead;
static t_AFCDirectoryClose pAFCDirectoryClose;
static t_AFCFileInfoOpen pAFCFileInfoOpen;
static t_AFCKeyValueRead pAFCKeyValueRead;
static t_AFCKeyValueClose pAFCKeyValueClose;
static t_AFCFileRefOpen pAFCFileRefOpen;
static t_AFCFileRefRead pAFCFileRefRead;
static t_AFCFileRefWrite pAFCFileRefWrite;
static t_AFCFileRefClose pAFCFileRefClose;
static t_AFCRemovePath pAFCRemovePath;
static t_AFCRenamePath pAFCRenamePath;
static t_AFCDirectoryCreate pAFCDirectoryCreate;
static t_AFCDeviceInfoOpen pAFCDeviceInfoOpen;

static HMODULE g_cf, g_md;
static void* g_notify;
static CFRunLoopRef g_runLoop;
static HANDLE g_loopThread=NULL;
static HANDLE g_loopReady=NULL;
static volatile LONG g_loopStop=0;
static CRITICAL_SECTION g_appleCs;
static volatile LONG g_appleCsInit=FALSE;
static volatile LONG g_appleUsers=0;
static __declspec(thread) int t_appleHeld=0;
static CRITICAL_SECTION g_afcIoCs;
static volatile LONG g_afcIoCsInit=0;
static volatile LONG g_afcIoUsers=0;
static __declspec(thread) int t_afcIoHeld=0;
static BOOL g_loaded=FALSE;
/* Notify callback must not wait on g_appleCs: the holder may be blocked on the run loop. */
#define APPLE_NOTE_MAX 32
struct AppleNote {
	am_device dev;
	unsigned int msg;
};
static AppleNote g_notes[APPLE_NOTE_MAX];
static int g_noteHead=0;
static int g_noteCount=0;
static CRITICAL_SECTION g_noteCs;
static BOOL g_noteCsInit=FALSE;
static int g_noteDrain=0;
static volatile LONG g_noteDrop=0;
static void DrainAppleNotes(void);

#define APPLE_MAX 8
#define APPLE_MAX_APPS 1024
#define APPLE_PHOTOS L"Photos"
#define APPLE_APPS L"Applications"
#define APPLE_PANICS L"Logs"
#define AFK_ROOT 1
#define AFK_APPS 2
#define AFK_AFC 3
#define AFK_PANIC_CACHE 4
#define AFK_PANIC_WAIT 5
#define APPLE_PANIC_MAX 4096
enum {
	AR_INVALID=-1,
	AR_ROOT=0,
	AR_PHOTOS,
	AR_PHOTOS_REL,
	AR_APPS,
	AR_APP,
	AR_APP_REL,
	AR_PANICS,
	AR_PANICS_REL,
	AR_DCIM_RAW
};
struct AppleApp {
	WCHAR name[128];
	char bundle[160];
	BOOL sharing;
	BOOL inplace;
	BOOL shareKnown;
};
struct ApplePhone {
	am_device dev;
	afc_connection afc;
	int sock;
	BOOL session;
	afc_connection appAfc;
	int appSock;
	char appBundle[160];
	char appRoot[40];
	BOOL appDocsOnly;
	LONG appXfer;
	LONG afcXfer;
	LONG panicXfer;
	BOOL xferGone; /* unplug while a copy still owns a connection; slot stays until the copy ends */
	void* appSvc;
	char appMiss[160];
	DWORD appMissTick;
	afc_connection panicAfc;
	void* panicSvc;
	int panicSock;
	int nPanicEnt;
	BOOL panicListed;
	DWORD panicFailTick;
	LONG panicBusy;
	WIN32_FIND_DATAW* panicEnt;
	WCHAR name[128];
	WCHAR udid[80];
	WCHAR ios[40];
	WCHAR build[40];
	WCHAR product[40];
	int napps;
	AppleApp apps[APPLE_MAX_APPS];
	int lastPaired;       /* 1=paired, 0=not paired, -1=not checked */
	int lastLockdownErr;  /* 0=ok, else mach_error_t */
	int lastAfcErr;       /* 0=ok, else 1 */
	int lastHouseArrestErr;
	int lastPanicErr;
	WCHAR lastErrorOp[128];
	WCHAR lastErrorTime[16];
	DWORD lastErrorCode;
	WCHAR lastErrorMsg[256];
};
static WCHAR g_mdLoadedPath[MAX_PATH]={0};
static WCHAR g_mdLoadedVersion[64]={0};
static ApplePhone g_phones[APPLE_MAX];
static int g_nphones=0;
static BOOL g_wsa=FALSE;

/* Listings are a snapshot in ents. An open AFC directory on this handle
   blocks F5, so there is no streaming dir/conn fallback. */
struct AppleFind {
	int magic;
	int phone;
	int kind;
	int index;
	WIN32_FIND_DATAW* ents;
	int nent;
};
#define APPLE_FIND_MAGIC 0x41464C44

static void AppleLock()
{
	/* Count first. Shutdown waits on this, and an uninitialized section is never entered. */
	InterlockedIncrement(&g_appleUsers);
	if (!g_appleCsInit) {
		InterlockedDecrement(&g_appleUsers);
		return;
	}
	EnterCriticalSection(&g_appleCs);
	if (!g_appleCsInit) {
		LeaveCriticalSection(&g_appleCs);
		InterlockedDecrement(&g_appleUsers);
		return;
	}
	t_appleHeld++;
	DrainAppleNotes();
}
static void AppleUnlock()
{
	if (t_appleHeld<=0)
		return;
	t_appleHeld--;
	LeaveCriticalSection(&g_appleCs);
	InterlockedDecrement(&g_appleUsers);
}
/* One Apple file connection is not safe for two threads. Held across a whole
   read, write, or delete, and never while AppleLock is held.
   Unlock does not close phones: ReadAfcNames returns while the caller still uses the connection. */
static void AfcIoLock(void)
{
	if (!g_afcIoCsInit)
		return;
	InterlockedIncrement(&g_afcIoUsers);
	EnterCriticalSection(&g_afcIoCs);
	t_afcIoHeld++;
}
static void AfcIoUnlock(void)
{
	if (t_afcIoHeld<=0)
		return;
	t_afcIoHeld--;
	LeaveCriticalSection(&g_afcIoCs);
	InterlockedDecrement(&g_afcIoUsers);
}
static BOOL AppleTryLock()
{
	InterlockedIncrement(&g_appleUsers);
	if (!g_appleCsInit || !TryEnterCriticalSection(&g_appleCs)) {
		InterlockedDecrement(&g_appleUsers);
		return FALSE;
	}
	if (!g_appleCsInit) {
		LeaveCriticalSection(&g_appleCs);
		InterlockedDecrement(&g_appleUsers);
		return FALSE;
	}
	t_appleHeld++;
	DrainAppleNotes();
	return TRUE;
}

static CFStringRef CfStr(const char* utf8)
{
	if (!pCFStringCreateWithCString)
		return NULL;
	return pCFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
}

static void CfToWide(CFStringRef s, WCHAR* out, int cch)
{
	out[0]=0;
	if (!s || !pCFStringGetCString)
		return;
	char utf8[512];
	if (pCFStringGetCString(s, utf8, sizeof(utf8), kCFStringEncodingUTF8))
		MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cch);
}

static CFTypeRef CopyRaw(am_device dev, const char* domain, const char* key)
{
	if (!pAMDeviceCopyValue || !key)
		return NULL;
	CFStringRef d=domain ? CfStr(domain) : NULL;
	CFStringRef k=CfStr(key);
	if (!k) {
		if (d) pCFRelease(d);
		return NULL;
	}
	CFTypeRef v=pAMDeviceCopyValue(dev, d, k);
	pCFRelease(k);
	if (d) pCFRelease(d);
	return v;
}

static BOOL CfAsI64(CFTypeRef v, long long* out)
{
	if (!v || !out || !pCFGetTypeID)
		return FALSE;
	CFTypeID t=pCFGetTypeID(v);
	if (pCFNumberGetTypeID && pCFNumberGetValue && t==pCFNumberGetTypeID()) {
		long long n=0;
		int i=0;
		double d=0;
		if (pCFNumberGetValue(v, kCFNumberLongLongType, &n)) { *out=n; return TRUE; }
		if (pCFNumberGetValue(v, kCFNumberSInt64Type, &n)) { *out=n; return TRUE; }
		if (pCFNumberGetValue(v, kCFNumberIntType, &i)) { *out=i; return TRUE; }
		if (pCFNumberGetValue(v, kCFNumberFloat64Type, &d)) { *out=(long long)(d>0 && d<=1.01 ? d*100.0+0.5 : d); return TRUE; }
		return FALSE;
	}
	if (pCFStringGetTypeID && t==pCFStringGetTypeID()) {
		WCHAR w[64];
		CfToWide((CFStringRef)v, w, 64);
		if (!w[0])
			return FALSE;
		*out=_wtoi64(w);
		return TRUE;
	}
	return FALSE;
}

static void CopyValue(am_device dev, const char* key, WCHAR* out, int cch)
{
	out[0]=0;
	CFTypeRef v=CopyRaw(dev, NULL, key);
	if (!v)
		return;
	if (pCFGetTypeID && pCFStringGetTypeID && pCFGetTypeID(v)==pCFStringGetTypeID())
		CfToWide((CFStringRef)v, out, cch);
	else {
		long long n=0;
		if (CfAsI64(v, &n))
			swprintf_s(out, cch, L"%lld", n);
	}
	pCFRelease(v);
}

static int CopyValueInt(am_device dev, const char* domain, const char* key)
{
	CFTypeRef v=CopyRaw(dev, domain, key);
	if (!v)
		return -1;
	long long n=0;
	BOOL ok=CfAsI64(v, &n);
	pCFRelease(v);
	if (!ok || n<0)
		return -1;
	return (int)n;
}

static BOOL CopyValueU64(am_device dev, const char* domain, const char* key, ULONGLONG* out)
{
	CFTypeRef v=CopyRaw(dev, domain, key);
	if (!v)
		return FALSE;
	long long n=0;
	BOOL ok=CfAsI64(v, &n) && n>=0;
	pCFRelease(v);
	if (!ok)
		return FALSE;
	*out=(ULONGLONG)n;
	return TRUE;
}

static void WideToUtf8(LPCWSTR w, char* u, int u8cch)
{
	if (!u || u8cch<=0)
		return;
	u[0]=0;
	if (!w)
		w=L"";
	if (WideCharToMultiByte(CP_UTF8, 0, w, -1, u, u8cch, NULL, NULL)>0)
		return;
	/* Buffer too small (or other error): convert the longest prefix that fits. */
	int wlen=(int)wcslen(w);
	int lo=0, hi=wlen, fit=0;
	while (lo<=hi) {
		int mid=lo+((hi-lo)/2);
		int need=WideCharToMultiByte(CP_UTF8, 0, w, mid, NULL, 0, NULL, NULL);
		if (need>0 && need<=u8cch-1) {
			fit=mid;
			lo=mid+1;
		} else
			hi=mid-1;
	}
	if (fit>0) {
		int n=WideCharToMultiByte(CP_UTF8, 0, w, fit, u, u8cch-1, NULL, NULL);
		if (n>0) {
			u[n]=0;
			return;
		}
	}
	u[0]=0;
}

/* AFCKeyValueRead returns aliases inside dict. AFCKeyValueClose frees them.
   Do not free(k)/free(v) — Apple's MobileDevice.dll will crash. */
static void AfcDictClose(afc_dictionary dict)
{
	if (dict && pAFCKeyValueClose)
		pAFCKeyValueClose(dict);
}

static BOOL AfcDictNext(afc_dictionary dict, char** k, char** v)
{
	if (k) *k=NULL;
	if (v) *v=NULL;
	if (!dict || !pAFCKeyValueRead || !k || !v)
		return FALSE;
	return pAFCKeyValueRead(dict, k, v)==0 && *k!=NULL;
}

static BOOL PathLooksLikeDir(afc_connection conn, const char* path)
{
	if (!pAFCFileInfoOpen || !pAFCKeyValueRead)
		return FALSE;
	afc_dictionary dict=NULL;
	if (pAFCFileInfoOpen(conn, path, &dict)!=0 || !dict)
		return FALSE;
	BOOL dir=FALSE;
	for (;;) {
		char *k=NULL, *v=NULL;
		if (!AfcDictNext(dict, &k, &v))
			break;
		if (v && (!strcmp(k, "st_ifmt") || !strcmp(k, "st_nlink"))) {
			if (v && strstr(v, "DIR"))
				dir=TRUE;
		}
		if (v && !strcmp(k, "st_ifmt") && strstr(v, "S_IFDIR"))
			dir=TRUE;
	}
	AfcDictClose(dict);
	return dir;
}

/* No sprintf_s/strcpy_s: those abort via invalid_parameter_handler on overflow. */
static BOOL AfcCopyStr(char* dst, size_t dstcch, const char* src)
{
	if (!dst || dstcch==0)
		return FALSE;
	if (!src) {
		dst[0]=0;
		return TRUE;
	}
	size_t n=strlen(src);
	if (n>=dstcch) {
		dst[0]=0;
		return FALSE;
	}
	memcpy(dst, src, n+1);
	return TRUE;
}

static BOOL AfcPathHasDotDot(const char* s)
{
	if (!s || !s[0])
		return FALSE;
	const char* p=s;
	while (*p) {
		while (*p=='/')
			p++;
		if (!*p)
			break;
		const char* seg=p;
		while (*p && *p!='/')
			p++;
		size_t n=(size_t)(p-seg);
		if (n==2 && seg[0]=='.' && seg[1]=='.')
			return TRUE;
	}
	return FALSE;
}

static BOOL AfcJoinSlash(char* dst, size_t dstcch, const char* left, const char* right)
{
	if (!dst || dstcch==0)
		return FALSE;
	if (!left) left="";
	if (!right) right="";
	if (AfcPathHasDotDot(left) || AfcPathHasDotDot(right)) {
		dst[0]=0;
		return FALSE;
	}
	size_t nl=strlen(left), nr=strlen(right);
	if (nl+1+nr>=dstcch) {
		dst[0]=0;
		return FALSE;
	}
	memcpy(dst, left, nl);
	dst[nl]='/';
	memcpy(dst+nl+1, right, nr+1);
	return TRUE;
}

static BOOL AfcPrepend(char* dst, size_t dstcch, const char* prefix)
{
	if (!dst || dstcch==0 || !prefix)
		return FALSE;
	size_t pre=strlen(prefix);
	size_t n=strlen(dst);
	if (pre+n>=dstcch) {
		dst[0]=0;
		return FALSE;
	}
	memmove(dst+pre, dst, n+1);
	memcpy(dst, prefix, pre);
	return TRUE;
}

static int AfcJoinChild(char* dst, size_t dstcch, const char* dir, const char* name, BOOL slashRoot)
{
	if (!dst || dstcch==0 || !name || !name[0])
		return -1;
	if (!strcmp(name, "..") || !strcmp(name, ".") || strchr(name, '/') || strchr(name, '\\'))
		return -1;
	BOOL ok;
	if (dir && dir[0] && strcmp(dir, "/")!=0 && strcmp(dir, ".")!=0)
		ok=AfcJoinSlash(dst, dstcch, dir, name);
	else if (slashRoot)
		ok=AfcJoinSlash(dst, dstcch, "", name);
	else
		ok=AfcCopyStr(dst, dstcch, name);
	return ok ? (int)strlen(dst) : -1;
}

static void FillFindFromAfc(afc_connection conn, const char* dirPath, const char* name, WIN32_FIND_DATAW* fd)
{
	memset(fd, 0, sizeof(*fd));
	MultiByteToWideChar(CP_UTF8, 0, name, -1, fd->cFileName, MAX_PATH);
	fd->dwFileAttributes=FILE_ATTRIBUTE_NORMAL;
	fd->ftLastWriteTime.dwHighDateTime=FT_NO_TIME_HIGH;
	fd->ftLastWriteTime.dwLowDateTime=FT_NO_TIME_LOW;
	char full[1024];
	if (AfcJoinChild(full, countof(full), dirPath, name, FALSE)<0)
		return;
	if (!pAFCFileInfoOpen || !pAFCKeyValueRead)
		return;
	afc_dictionary dict=NULL;
	int infoErr=-1;
	__try {
		infoErr=pAFCFileInfoOpen(conn, full, &dict);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		infoErr=-1;
		dict=NULL;
	}
	if (infoErr!=0 || !dict)
		return;
	FILETIME mt, bt;
	BOOL hasMt=FALSE, hasBt=FALSE;
	for (;;) {
		char *k=NULL, *v=NULL;
		if (!AfcDictNext(dict, &k, &v))
			break;
		if (!v)
			continue;
		if (!strcmp(k, "st_ifmt") && (strstr(v, "DIR") || strstr(v, "S_IFDIR")))
			fd->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
		if (!strcmp(k, "st_size")) {
			ULONGLONG sz=_strtoui64(v, NULL, 10);
			fd->nFileSizeHigh=(DWORD)(sz>>32);
			fd->nFileSizeLow=(DWORD)sz;
		}
		if (!strcmp(k, "st_mtime"))
			hasMt=AppleFileTimeFromAfcRaw(_strtoui64(v, NULL, 10), &mt);
		if (!strcmp(k, "st_birthtime"))
			hasBt=AppleFileTimeFromAfcRaw(_strtoui64(v, NULL, 10), &bt);
	}
	AfcDictClose(dict);
	if (hasMt)
		fd->ftLastWriteTime=mt;
	if (hasBt)
		fd->ftCreationTime=bt;
	else if (hasMt)
		fd->ftCreationTime=mt;
	if (fd->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
		fd->nFileSizeHigh=0;
		fd->nFileSizeLow=0;
	}
}

static void CloseAppAfc(ApplePhone* p)
{
	if (!p)
		return;
	if (p->appXfer)
		return;
	if (p->appAfc && pAFCConnectionClose) {
		__try { pAFCConnectionClose(p->appAfc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		p->appAfc=NULL;
	}
	p->appSock=0;
	p->appBundle[0]=0;
	p->appRoot[0]=0;
	p->appDocsOnly=FALSE;
	if (p->appSvc && pAMDServiceConnectionInvalidate) {
		__try { pAMDServiceConnectionInvalidate(p->appSvc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	p->appSvc=NULL;
}

static void ClosePanicAfc(ApplePhone* p)
{
	if (!p)
		return;
	if (p->panicXfer)
		return;
	if (p->panicAfc && pAFCConnectionClose) {
		__try { pAFCConnectionClose(p->panicAfc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		p->panicAfc=NULL;
	}
	if (p->panicSvc && pAMDServiceConnectionInvalidate) {
		__try { pAMDServiceConnectionInvalidate(p->panicSvc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	p->panicSvc=NULL;
	p->panicSock=0;
	p->nPanicEnt=0;
	p->panicListed=FALSE;
	free(p->panicEnt);
	p->panicEnt=NULL;
}

static void SetPhoneLastError(ApplePhone* p, LPCWSTR opRu, LPCWSTR opEn, DWORD code, LPCWSTR msgRu, LPCWSTR msgEn)
{
	if (!p) return;
	BOOL ru=(GetPluginUiLanguage()==1);
	SYSTEMTIME st;
	GetLocalTime(&st);
	swprintf_s(p->lastErrorTime, countof(p->lastErrorTime), L"%02d:%02d", st.wHour, st.wMinute);
	wcslcpy(p->lastErrorOp, ru ? (opRu ? opRu : L"") : (opEn ? opEn : L""), countof(p->lastErrorOp));
	p->lastErrorCode=code;
	wcslcpy(p->lastErrorMsg, ru ? (msgRu ? msgRu : L"") : (msgEn ? msgEn : L""), countof(p->lastErrorMsg));
}

static BOOL EnsureLockdown(ApplePhone* p)
{
	if (!p || !p->dev)
		return FALSE;
	if (p->session)
		return TRUE;
	if (!pAMDeviceConnect)
		return FALSE;
	mach_error_t err=pAMDeviceConnect(p->dev);
	if (err!=0) {
		p->lastLockdownErr=err;
		SetPhoneLastError(p, L"Подключение", L"Connection", (DWORD)err, L"Не удалось подключиться к usbmuxd.", L"Failed to connect to usbmuxd.");
		return FALSE;
	}
	if (!pAMDeviceIsPaired || !pAMDeviceIsPaired(p->dev)) {
		p->lastPaired=0;
		p->lastLockdownErr=0xE800001A;
		if (pAMDeviceDisconnect)
			pAMDeviceDisconnect(p->dev);
		SetPhoneLastError(p, L"Проверка доверия", L"Trust check", 0xE800001A, L"iPhone не сопряжён. Нажмите «Доверять» на экране телефона.", L"iPhone is not paired. Tap \"Trust\" on phone screen.");
		return FALSE;
	}
	p->lastPaired=1;
	if (pAMDeviceValidatePairing && (err=pAMDeviceValidatePairing(p->dev))!=0) {
		p->lastLockdownErr=err;
		if (pAMDeviceDisconnect)
			pAMDeviceDisconnect(p->dev);
		SetPhoneLastError(p, L"Сопряжение", L"Pairing", (DWORD)err, L"Ошибка сопряжения (введите код на iPhone).", L"Pairing error (enter passcode on iPhone).");
		return FALSE;
	}
	if (pAMDeviceStartSession && (err=pAMDeviceStartSession(p->dev))!=0) {
		p->lastLockdownErr=err;
		if (pAMDeviceDisconnect)
			pAMDeviceDisconnect(p->dev);
		SetPhoneLastError(p, L"Сессия lockdown", L"Lockdown session", (DWORD)err, L"Не удалось начать сессию lockdown.", L"Failed to start lockdown session.");
		return FALSE;
	}
	p->lastLockdownErr=0;
	p->session=TRUE;
	return TRUE;
}

static BOOL StartNamedService(ApplePhone* p, const char* name, int* sock)
{
	*sock=0;
	if (!EnsureLockdown(p))
		return FALSE;
	CFStringRef svc=CfStr(name);
	if (!svc)
		return FALSE;
	int s=0;
	if (pAMDeviceStartService && pAMDeviceStartService(p->dev, svc, &s, NULL)==0 && s) {
		pCFRelease(svc);
		*sock=s;
		return TRUE;
	}
	if (pAMDeviceSecureStartService && pAMDServiceConnectionGetSocket) {
		void* conn=NULL;
		if (pAMDeviceSecureStartService(p->dev, svc, NULL, &conn)==0 && conn) {
			s=pAMDServiceConnectionGetSocket(conn);
			if (s) {
				pCFRelease(svc);
				*sock=s;
				return TRUE;
			}
		}
	}
	pCFRelease(svc);
	return FALSE;
}

static void CloseAppleSock(int* sock)
{
	if (!sock || *sock==0)
		return;
	closesocket(*sock);
	*sock=0;
}

static BOOL AfcOpenAny(void* handle, afc_connection* out)
{
	*out=NULL;
	if (!handle || !pAFCConnectionOpen)
		return FALSE;
	BOOL ok=FALSE;
	__try {
		if (pAFCConnectionOpen(handle, 0, out)==0 && *out)
			ok=TRUE;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		*out=NULL;
		ok=FALSE;
	}
	return ok;
}

static void AfcConnDiscard(afc_connection conn, int* sock);

static BOOL EnsureSession(ApplePhone* p)
{
	if (!p || !p->dev)
		return FALSE;
	if (p->session && p->afc)
		return TRUE;
	if (!EnsureLockdown(p))
		return FALSE;
	if (p->afc)
		return TRUE;
	int sock=0;
	if (!StartNamedService(p, "com.apple.afc", &sock)) {
		p->lastAfcErr=1;
		SetPhoneLastError(p, L"Файловый доступ (AFC)", L"File access (AFC)", 0xE8000001, L"com.apple.afc не запустился. Разблокируйте экран iPhone.", L"com.apple.afc failed to start. Unlock iPhone screen.");
		return FALSE;
	}
	afc_connection conn=NULL;
	if (!AfcOpenAny((void*)(intptr_t)(unsigned)sock, &conn) || !conn) {
		p->lastAfcErr=2;
		CloseAppleSock(&sock);
		SetPhoneLastError(p, L"Файловый доступ (AFC)", L"File access (AFC)", 0xE8000002, L"AFCConnectionOpen не удалось инициализировать.", L"Failed to initialize AFCConnectionOpen.");
		return FALSE;
	}
	p->lastAfcErr=0;
	AppleLock();
	if (p->afc && p->afc!=conn) {
		AppleUnlock();
		/* AFCConnectionClose owns the socket. closesocket would close a reused handle. */
		AfcConnDiscard(conn, &sock);
		return TRUE;
	}
	p->sock=sock;
	p->afc=conn;
	AppleUnlock();
	return TRUE;
}

static BOOL PhoneXferBusy(const ApplePhone* p)
{
	return p && (p->afcXfer || p->appXfer || p->panicXfer);
}

static BOOL AnyXferBusy(void)
{
	for (int i=0;i<g_nphones;i++) {
		if (PhoneXferBusy(&g_phones[i]))
			return TRUE;
	}
	return FALSE;
}

static BOOL AnyPanicBusy(void)
{
	for (int i=0;i<g_nphones;i++) {
		if (g_phones[i].panicBusy)
			return TRUE;
	}
	return FALSE;
}

/* 1 root afc, 2 app house_arrest, 3 panic logs. Kind is remembered by the
   copy so a later close can null the pointer without losing the decrement. */
static int XferKindOf(const ApplePhone* p, afc_connection conn)
{
	if (!p || !conn)
		return 0;
	if (conn==p->afc)
		return 1;
	if (conn==p->appAfc)
		return 2;
	if (conn==p->panicAfc)
		return 3;
	return 0;
}

static void PhoneRemoveSlot(int i)
{
	if (i<0 || i>=g_nphones)
		return;
	g_phones[i]=g_phones[g_nphones-1];
	memset(&g_phones[g_nphones-1], 0, sizeof(g_phones[0]));
	g_nphones--;
}

static void DropPhoneSession(ApplePhone* p)
{
	if (!p)
		return;
	/* Snapshot before CloseAppAfc / ClosePanicAfc clear the pointers.
	   A second drop (sweep after the copy) must not Disconnect again. */
	/* Logs open runs off the UI thread and uses this phone's lockdown
	   session. Disconnecting or compacting the slot under that call
	   faults inside MobileDevice.dll. The open clears panicBusy. */
	if (p->panicBusy)
		return;
	BOOL live=(p->session || p->afc || p->appAfc || p->panicAfc || p->appSvc || p->panicSvc);
	CloseAppAfc(p);
	ClosePanicAfc(p);
	/* FsDisconnectW runs on refresh while a copy may still be reading.
	   Closing the service socket or the lockdown session under that
	   read faults inside MobileDevice.dll. */
	if (PhoneXferBusy(p))
		return;
	if (p->afc && pAFCConnectionClose) {
		__try { pAFCConnectionClose(p->afc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		p->afc=NULL;
	}
	if (p->session && pAMDeviceStopSession) {
		__try { pAMDeviceStopSession(p->dev); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		p->session=FALSE;
	}
	if (live && p->dev && pAMDeviceDisconnect) {
		__try { pAMDeviceDisconnect(p->dev); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
}

/* A copy keeps a raw ApplePhone*. Compacting g_phones under that pointer
   drops the counter and the connection. Sweep only once nothing is in flight. */
static void SweepGonePhones(void)
{
	if (AnyXferBusy() || AnyPanicBusy() || g_afcIoUsers!=0)
		return;
	for (int i=0;i<g_nphones;) {
		if (!g_phones[i].xferGone) {
			i++;
			continue;
		}
		DropPhoneSession(&g_phones[i]);
		PhoneRemoveSlot(i);
	}
}

static void XferAddKind(ApplePhone* p, int kind, int delta)
{
	if (!p || !kind || !delta)
		return;
	if (kind==1)
		p->afcXfer+=delta;
	else if (kind==2)
		p->appXfer+=delta;
	else if (kind==3)
		p->panicXfer+=delta;
	else
		return;
	if (delta<0)
		SweepGonePhones();
}

static void PhonePinAfc(ApplePhone* p)
{
	if (!p)
		return;
	AppleLock();
	XferAddKind(p, 1, 1);
	AppleUnlock();
}

static void PhoneUnpinAfc(ApplePhone* p)
{
	if (!p)
		return;
	AppleLock();
	XferAddKind(p, 1, -1);
	AppleUnlock();
}

static void ClosePhone(ApplePhone* p)
{
	if (!p)
		return;
	DropPhoneSession(p);
	p->napps=0;
}

static DWORD g_sessionResetTick=0;
#define APPLE_SESSION_RESET_MS (60*1000)

void AppleMdResetSessions(void)
{
	AppleLock();
	for (int i=0;i<g_nphones;i++)
		DropPhoneSession(&g_phones[i]);
	AppleUnlock();
	g_sessionResetTick=GetTickCount();
}

/* 2.3.1 dropped every session on each plugin-root listing so a wedged
   AFC/lockdown could not freeze the next folder open. Phones themselves
   come from the notification queue. F2 may still recover, once a minute. */
void AppleMdResetSessionsCached(void)
{
	DWORD now=GetTickCount();
	if (g_sessionResetTick && (now-g_sessionResetTick)<APPLE_SESSION_RESET_MS)
		return;
	AppleMdResetSessions();
}

static ApplePhone* FindPhoneByName(LPCWSTR name)
{
	for (int i=0;i<g_nphones;i++) {
		if (_wcsicmp(g_phones[i].name, name)==0)
			return &g_phones[i];
	}
	return NULL;
}

static void PhoneKey(const ApplePhone* p, WCHAR* out, int cch)
{
	if (!out || cch<=0)
		return;
	out[0]=0;
	if (!p)
		return;
	if (p->udid[0])
		wcslcpy(out, p->udid, cch);
	else if (p->name[0])
		wcslcpy(out, p->name, cch);
	else
		wcslcpy(out, L"phone", cch);
}

/* Index saved across AppleUnlock. Disconnect compacts g_phones: the last
   live phone moves into the hole and the tail is memset. The index is then
   out of range, zero, or a different phone. */
static ApplePhone* PhoneAfterUnlock(int phoneIdx, const WCHAR* key)
{
	if (phoneIdx<0 || phoneIdx>=g_nphones || !key || !key[0])
		return NULL;
	ApplePhone* p=&g_phones[phoneIdx];
	WCHAR now[80];
	PhoneKey(p, now, 80);
	if (_wcsicmp(now, key)!=0)
		return NULL;
	return p;
}

static void NotePush(am_device dev, unsigned int msg)
{
	if (!g_noteCsInit || !dev)
		return;
	EnterCriticalSection(&g_noteCs);
	if (g_noteCount>=APPLE_NOTE_MAX) {
		InterlockedIncrement(&g_noteDrop);
		g_noteHead=(g_noteHead+1)%APPLE_NOTE_MAX;
		g_noteCount--;
	}
	int tail=(g_noteHead+g_noteCount)%APPLE_NOTE_MAX;
	g_notes[tail].dev=dev;
	g_notes[tail].msg=msg;
	g_noteCount++;
	LeaveCriticalSection(&g_noteCs);
}

static BOOL NotePop(AppleNote* out)
{
	if (!g_noteCsInit || !out)
		return FALSE;
	EnterCriticalSection(&g_noteCs);
	if (g_noteCount<=0) {
		LeaveCriticalSection(&g_noteCs);
		return FALSE;
	}
	*out=g_notes[g_noteHead];
	g_noteHead=(g_noteHead+1)%APPLE_NOTE_MAX;
	g_noteCount--;
	LeaveCriticalSection(&g_noteCs);
	return TRUE;
}

static void InfoCacheClear(LPCWSTR name);

static void ApplyAppleNotify(am_device dev, unsigned int msg)
{
	/* info->dev lifetime is Apple's. Caller holds AppleLock. */
	int slot=-1;
	/* Do not add C++ objects with destructors in this __try: SEH will skip them. */
	__try {
		if (msg==ADNCI_MSG_CONNECTED && g_nphones<APPLE_MAX && pAMDeviceConnect) {
			BOOL known=FALSE;
			for (int i=0;i<g_nphones;i++) {
				if (g_phones[i].dev==dev) {
					known=TRUE;
					break;
				}
			}
			if (!known && pAMDeviceConnect(dev)==0) {
				slot=g_nphones;
				ApplePhone* p=&g_phones[slot];
				memset(p, 0, sizeof(*p));
				p->lastPaired=-1;
				p->lastAfcErr=-1;
				p->lastHouseArrestErr=-1;
				p->lastPanicErr=-1;
				p->dev=dev;
				CopyValue(dev, "DeviceName", p->name, 128);
				CopyValue(dev, "UniqueDeviceID", p->udid, 80);
				CopyValue(dev, "ProductVersion", p->ios, 40);
				CopyValue(dev, "BuildVersion", p->build, 40);
				CopyValue(dev, "ProductType", p->product, 40);
				WCHAR dclass[40];
				CopyValue(dev, "DeviceClass", dclass, 40);
				BOOL isPhone=FALSE;
				if (!p->product[0] && !dclass[0])
					isPhone=TRUE;
				else if (wcsstr(p->product, L"iPhone") || wcsstr(p->product, L"iPad") || wcsstr(p->product, L"iPod") ||
					wcsstr(dclass, L"iPhone") || wcsstr(dclass, L"iPad") || wcsstr(dclass, L"iPod"))
					isPhone=TRUE;
				if (!isPhone) {
					if (pAMDeviceDisconnect)
						pAMDeviceDisconnect(dev);
					memset(p, 0, sizeof(*p));
					slot=-1;
				} else {
					if (!p->name[0]) {
						if (dclass[0])
							wcslcpy(p->name, dclass, 128);
						else if (p->product[0])
							wcslcpy(p->name, p->product, 128);
						else
							wcslcpy(p->name, L"iPhone", 128);
					}
					WCHAR unique[128];
					wcslcpy(unique, p->name, 128);
					for (int extra=2;; extra++) {
						BOOL clash=FALSE;
						for (int i=0;i<g_nphones;i++) {
							if (_wcsicmp(g_phones[i].name, unique)==0) {
								clash=TRUE;
								break;
							}
						}
						if (!clash || extra>APPLE_MAX+1)
							break;
						swprintf_s(unique, countof(unique), L"%s (%d)", p->name, extra);
					}
					wcslcpy(p->name, unique, 128);
					if (pAMDeviceDisconnect)
						pAMDeviceDisconnect(dev);
					g_nphones++;
					slot=-1;
				}
			}
		} else if (msg==ADNCI_MSG_DISCONNECTED) {
			for (int i=0;i<g_nphones;i++) {
				if (g_phones[i].dev==dev) {
					InfoCacheClear(g_phones[i].name);
					/* A copy or a Logs open holds an ApplePhone* into this array.
					   Compacting under either one moves that pointer. */
					BOOL busy=AnyXferBusy() || AnyPanicBusy();
					ClosePhone(&g_phones[i]);
					if (busy || PhoneXferBusy(&g_phones[i]) || g_phones[i].panicBusy) {
						g_phones[i].xferGone=TRUE;
						break;
					}
					PhoneRemoveSlot(i);
					break;
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if (slot>=0 && slot<APPLE_MAX)
			memset(&g_phones[slot], 0, sizeof(g_phones[0]));
	}
}

static void MdLog(const char* line);

static void DrainAppleNotes(void)
{
	if (g_noteDrain)
		return;
	if (InterlockedCompareExchange(&g_loopStop, 0, 0)!=0)
		return;
	g_noteDrain=1;
	int spins=APPLE_NOTE_MAX*4;
	AppleNote ev;
	while (spins-->0 && NotePop(&ev))
		ApplyAppleNotify(ev.dev, ev.msg);
	if (InterlockedExchange(&g_noteDrop, 0))
		MdLog("apple notify dropped");
	g_noteDrain=0;
}

static void OnAppleNotify(am_device_notification_callback_info* info, void*)
{
	/* CFRunLoop thread. Must not wait on AppleLock: StartService blocks on this loop. */
	if (!info || !info->dev)
		return;
	if (InterlockedCompareExchange(&g_loopStop, 0, 0)!=0)
		return;
	NotePush(info->dev, info->msg);
	if (!AppleTryLock())
		return;
	AppleUnlock();
}

static BOOL DirExistsW(LPCWSTR p)
{
	DWORD a=GetFileAttributesW(p);
	return (a!=INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static BOOL FileExistsW(LPCWSTR p)
{
	DWORD a=GetFileAttributesW(p);
	return a!=INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void EnsureDirW(LPCWSTR path)
{
	WCHAR tmp[MAX_PATH];
	wcslcpy(tmp, path, MAX_PATH);
	for (WCHAR* p=tmp+3; *p; p++) {
		if (*p=='\\') {
			*p=0;
			CreateDirectoryW(tmp, NULL);
			*p='\\';
		}
	}
	CreateDirectoryW(tmp, NULL);
}

static BOOL GetProcessDir(LPCWSTR exeName, WCHAR* dir, int cch)
{
	HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap==INVALID_HANDLE_VALUE)
		return FALSE;
	PROCESSENTRY32W pe;
	memset(&pe, 0, sizeof(pe));
	pe.dwSize=sizeof(pe);
	BOOL ok=FALSE;
	if (Process32FirstW(snap, &pe)) {
		do {
			if (_wcsicmp(pe.szExeFile, exeName)!=0)
				continue;
			HANDLE hp=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
			if (!hp)
				continue;
			WCHAR path[MAX_PATH];
			DWORD n=MAX_PATH;
			if (QueryFullProcessImageNameW(hp, 0, path, &n)) {
				WCHAR* slash=wcsrchr(path, '\\');
				if (slash) {
					*slash=0;
					wcslcpy(dir, path, cch);
					ok=TRUE;
				}
			}
			CloseHandle(hp);
			if (ok)
				break;
		} while (Process32NextW(snap, &pe));
	}
	CloseHandle(snap);
	return ok;
}

static BOOL ApplePkgLooksValid(LPCWSTR pkg)
{
#ifdef _WIN64
	WCHAR a[MAX_PATH], b[MAX_PATH];
	swprintf_s(a, countof(a), L"%s\\MobileDevice.dll", pkg);
	swprintf_s(b, countof(b), L"%s\\CoreFoundation.dll", pkg);
	return FileExistsW(a) && FileExistsW(b);
#else
	WCHAR a[MAX_PATH], b[MAX_PATH];
	swprintf_s(a, countof(a), L"%s\\AMDS32\\MobileDevice.dll", pkg);
	swprintf_s(b, countof(b), L"%s\\VFS\\ProgramFilesCommonX86\\Apple\\Apple Application Support\\CoreFoundation.dll", pkg);
	return FileExistsW(a) && FileExistsW(b);
#endif
}

static BOOL FindApplePackage(WCHAR* pkg, int cch)
{
	if (GetProcessDir(L"AppleMobileDeviceProcess.exe", pkg, cch) && ApplePkgLooksValid(pkg))
		return TRUE;
	WCHAR pf[MAX_PATH], apps[MAX_PATH];
	if (!GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH))
		return FALSE;
	swprintf_s(apps, countof(apps), L"%s\\WindowsApps", pf);
	WCHAR spec[MAX_PATH];
	swprintf_s(spec, countof(spec), L"%s\\AppleInc.AppleDevices_*", apps);
	WIN32_FIND_DATAW fd;
	HANDLE h=FindFirstFileW(spec, &fd);
	if (h==INVALID_HANDLE_VALUE)
		return FALSE;
	BOOL ok=FALSE;
	do {
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			continue;
		if (wcsstr(fd.cFileName, L"_neutral_"))
			continue;
		swprintf_s(pkg, cch, L"%s\\%s", apps, fd.cFileName);
		if (ApplePkgLooksValid(pkg)) {
			ok=TRUE;
			break;
		}
	} while (FindNextFileW(h, &fd));
	FindClose(h);
	return ok;
}

/* File and product versions from VERSIONINFO. FALSE when the file has none. */
static BOOL DllResourceVersion(LPCWSTR path, DWORD* fileMS, DWORD* fileLS, DWORD* prodMS, DWORD* prodLS)
{
	DWORD handle=0;
	DWORD bytes=GetFileVersionInfoSizeW(path, &handle);
	if (!bytes)
		return FALSE;
	void* buf=malloc(bytes);
	if (!buf)
		return FALSE;
	BOOL ok=FALSE;
	if (GetFileVersionInfoW(path, 0, bytes, buf)) {
		VS_FIXEDFILEINFO* info=NULL;
		UINT len=0;
		if (VerQueryValueW(buf, L"\\", (LPVOID*)&info, &len) && info && len>=sizeof(*info)
			&& info->dwSignature==0xFEEF04BD) {
			*fileMS=info->dwFileVersionMS;
			*fileLS=info->dwFileVersionLS;
			*prodMS=info->dwProductVersionMS;
			*prodLS=info->dwProductVersionLS;
			ok=TRUE;
		}
	}
	free(buf);
	return ok;
}

/* CopyFile preserves the source mtime, so size+mtime misses an Apple Devices
   update that ships the same number of bytes with the same timestamp.
   VERSIONINFO is the build identity. No version resource on either file
   leaves size+mtime as the only signal. */
static BOOL SameStagedDll(LPCWSTR src, LPCWSTR dst, const WIN32_FILE_ATTRIBUTE_DATA* sa, const WIN32_FILE_ATTRIBUTE_DATA* da)
{
	if (sa->nFileSizeLow!=da->nFileSizeLow || sa->nFileSizeHigh!=da->nFileSizeHigh)
		return FALSE;
	if (CompareFileTime(&sa->ftLastWriteTime, &da->ftLastWriteTime)!=0)
		return FALSE;
	DWORD sfMS=0, sfLS=0, spMS=0, spLS=0;
	DWORD dfMS=0, dfLS=0, dpMS=0, dpLS=0;
	BOOL sv=DllResourceVersion(src, &sfMS, &sfLS, &spMS, &spLS);
	BOOL dv=DllResourceVersion(dst, &dfMS, &dfLS, &dpMS, &dpLS);
	if (!sv && !dv)
		return TRUE;
	if (!sv || !dv)
		return FALSE;
	return sfMS==dfMS && sfLS==dfLS && spMS==dpMS && spLS==dpLS;
}

static BOOL CopyOneDll(LPCWSTR srcDir, LPCWSTR name, LPCWSTR dstDir)
{
	WCHAR src[MAX_PATH], dst[MAX_PATH];
	swprintf_s(src, countof(src), L"%s\\%s", srcDir, name);
	swprintf_s(dst, countof(dst), L"%s\\%s", dstDir, name);
	if (!FileExistsW(src))
		return FALSE;
	WIN32_FILE_ATTRIBUTE_DATA sa, da;
	if (GetFileAttributesExW(dst, GetFileExInfoStandard, &da) &&
		GetFileAttributesExW(src, GetFileExInfoStandard, &sa) &&
		SameStagedDll(src, dst, &sa, &da))
		return TRUE;
	return CopyFileW(src, dst, FALSE)!=0;
}

static BOOL StageAppleDlls(LPCWSTR pkg, WCHAR* dest, int destcch)
{
	WCHAR local[MAX_PATH];
	if (!GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH) || !local[0])
		return FALSE;
#ifdef _WIN64
	swprintf_s(dest, destcch, L"%s\\MobileDevices\\amds64", local);
#else
	swprintf_s(dest, destcch, L"%s\\MobileDevices\\amds32", local);
#endif
	EnsureDirW(dest);
	static const WCHAR* names[]={
		L"ASL.dll", L"CFNetwork.dll", L"CoreFoundation.dll", L"MobileDevice.dll",
		L"objc.dll", L"pthreadVC2.dll", L"libdispatch.dll", L"zlib1.dll", L"zlib.dll",
		L"icudt62.dll", L"libicuin.dll", L"libicuuc.dll", L"icui18n.dll", L"icuuc.dll",
		L"SQLite3.dll", L"ssl-46.dll", L"crypto-44.dll", L"libxml2.dll", L"libxslt.dll",
		L"libtidy.dll", L"Foundation.dll", L"AirTrafficHost.dll", L"dnssd.dll",
		L"mDNSResponderDLL.dll", L"DeviceLink.dll", L"SyncServices.dll"
	};
#ifdef _WIN64
	for (int i=0;i<(int)(sizeof(names)/sizeof(names[0]));i++)
		CopyOneDll(pkg, names[i], dest);
#else
	WCHAR aas[MAX_PATH], amds32[MAX_PATH];
	swprintf_s(aas, countof(aas), L"%s\\VFS\\ProgramFilesCommonX86\\Apple\\Apple Application Support", pkg);
	swprintf_s(amds32, countof(amds32), L"%s\\AMDS32", pkg);
	for (int i=0;i<(int)(sizeof(names)/sizeof(names[0]));i++) {
		if (!CopyOneDll(aas, names[i], dest))
			CopyOneDll(amds32, names[i], dest);
	}
#endif
	WCHAR md[MAX_PATH];
	swprintf_s(md, countof(md), L"%s\\MobileDevice.dll", dest);
	WCHAR cf[MAX_PATH];
	swprintf_s(cf, countof(cf), L"%s\\CoreFoundation.dll", dest);
	return FileExistsW(md) && FileExistsW(cf);
}

static DWORD WINAPI AppleLoopThread(LPVOID)
{
	mach_error_t err=-1;
	if (pCFRunLoopGetCurrent)
		g_runLoop=pCFRunLoopGetCurrent();
	if (pAMDeviceNotificationSubscribe)
		err=pAMDeviceNotificationSubscribe(OnAppleNotify, 0, 0, NULL, &g_notify);
	if (g_loopReady)
		SetEvent(g_loopReady);
	if (err==0 && pCFRunLoopRun && InterlockedCompareExchange(&g_loopStop, 0, 0)==0)
		pCFRunLoopRun();
	return 0;
}

static BOOL BindAppleProcs()
{
	pCFStringCreateWithCString=(t_CFStringCreateWithCString)GetProcAddress(g_cf, "CFStringCreateWithCString");
	pCFStringGetCString=(t_CFStringGetCString)GetProcAddress(g_cf, "CFStringGetCString");
	pCFRelease=(t_CFRelease)GetProcAddress(g_cf, "CFRelease");
	pCFRunLoopGetCurrent=(t_CFRunLoopGetCurrent)GetProcAddress(g_cf, "CFRunLoopGetCurrent");
	pCFRunLoopRun=(t_CFRunLoopRun)GetProcAddress(g_cf, "CFRunLoopRun");
	pCFRunLoopStop=(t_CFRunLoopStop)GetProcAddress(g_cf, "CFRunLoopStop");
	pAMDeviceNotificationSubscribe=(t_AMDeviceNotificationSubscribe)GetProcAddress(g_md, "AMDeviceNotificationSubscribe");
	pAMDeviceNotificationUnsubscribe=(t_AMDeviceNotificationUnsubscribe)GetProcAddress(g_md, "AMDeviceNotificationUnsubscribe");
	pAMDeviceConnect=(t_AMDeviceConnect)GetProcAddress(g_md, "AMDeviceConnect");
	pAMDeviceDisconnect=(t_AMDeviceDisconnect)GetProcAddress(g_md, "AMDeviceDisconnect");
	pAMDeviceIsPaired=(t_AMDeviceIsPaired)GetProcAddress(g_md, "AMDeviceIsPaired");
	pAMDeviceValidatePairing=(t_AMDeviceValidatePairing)GetProcAddress(g_md, "AMDeviceValidatePairing");
	pAMDeviceStartSession=(t_AMDeviceStartSession)GetProcAddress(g_md, "AMDeviceStartSession");
	pAMDeviceStopSession=(t_AMDeviceStopSession)GetProcAddress(g_md, "AMDeviceStopSession");
	pAMDeviceCopyValue=(t_AMDeviceCopyValue)GetProcAddress(g_md, "AMDeviceCopyValue");
	pAMDeviceStartService=(t_AMDeviceStartService)GetProcAddress(g_md, "AMDeviceStartService");
	pAMDeviceSecureStartService=(t_AMDeviceSecureStartService)GetProcAddress(g_md, "AMDeviceSecureStartService");
	pAMDeviceStartHouseArrestService=(t_AMDeviceStartHouseArrestService)GetProcAddress(g_md, "AMDeviceStartHouseArrestService");
	pAMDeviceCreateHouseArrestService=(t_AMDeviceCreateHouseArrestService)GetProcAddress(g_md, "AMDeviceCreateHouseArrestService");
	pAMDServiceConnectionGetSocket=(t_AMDServiceConnectionGetSocket)GetProcAddress(g_md, "AMDServiceConnectionGetSocket");
	pAMDServiceConnectionSend=(t_AMDServiceConnectionSend)GetProcAddress(g_md, "AMDServiceConnectionSend");
	pAMDServiceConnectionReceive=(t_AMDServiceConnectionReceive)GetProcAddress(g_md, "AMDServiceConnectionReceive");
	pAMDServiceConnectionGetSecureIOContext=(t_AMDServiceConnectionGetSecureIOContext)GetProcAddress(g_md, "AMDServiceConnectionGetSecureIOContext");
	pAMDServiceConnectionInvalidate=(t_AMDServiceConnectionInvalidate)GetProcAddress(g_md, "AMDServiceConnectionInvalidate");
	pAFCConnectionSetSecureContext=(t_AFCConnectionSetSecureContext)GetProcAddress(g_md, "AFCConnectionSetSecureContext");
	pAFCConnectionOpen=(t_AFCConnectionOpen)GetProcAddress(g_md, "AFCConnectionOpen");
	pAFCConnectionClose=(t_AFCConnectionClose)GetProcAddress(g_md, "AFCConnectionClose");
	pAFCDirectoryOpen=(t_AFCDirectoryOpen)GetProcAddress(g_md, "AFCDirectoryOpen");
	pAFCDirectoryRead=(t_AFCDirectoryRead)GetProcAddress(g_md, "AFCDirectoryRead");
	pAFCDirectoryClose=(t_AFCDirectoryClose)GetProcAddress(g_md, "AFCDirectoryClose");
	pAFCFileInfoOpen=(t_AFCFileInfoOpen)GetProcAddress(g_md, "AFCFileInfoOpen");
	pAFCKeyValueRead=(t_AFCKeyValueRead)GetProcAddress(g_md, "AFCKeyValueRead");
	pAFCKeyValueClose=(t_AFCKeyValueClose)GetProcAddress(g_md, "AFCKeyValueClose");
	pAFCFileRefOpen=(t_AFCFileRefOpen)GetProcAddress(g_md, "AFCFileRefOpen");
	pAFCFileRefRead=(t_AFCFileRefRead)GetProcAddress(g_md, "AFCFileRefRead");
	pAFCFileRefWrite=(t_AFCFileRefWrite)GetProcAddress(g_md, "AFCFileRefWrite");
	pAFCFileRefClose=(t_AFCFileRefClose)GetProcAddress(g_md, "AFCFileRefClose");
	pAFCRemovePath=(t_AFCRemovePath)GetProcAddress(g_md, "AFCRemovePath");
	pAFCRenamePath=(t_AFCRenamePath)GetProcAddress(g_md, "AFCRenamePath");
	pAFCDirectoryCreate=(t_AFCDirectoryCreate)GetProcAddress(g_md, "AFCDirectoryCreate");
	pAFCDeviceInfoOpen=(t_AFCDeviceInfoOpen)GetProcAddress(g_md, "AFCDeviceInfoOpen");
	pCFGetTypeID=(t_CFGetTypeID)GetProcAddress(g_cf, "CFGetTypeID");
	pCFStringGetTypeID=(t_CFStringGetTypeID)GetProcAddress(g_cf, "CFStringGetTypeID");
	pCFArrayGetTypeID=(t_CFArrayGetTypeID)GetProcAddress(g_cf, "CFArrayGetTypeID");
	pCFDictionaryGetTypeID=(t_CFDictionaryGetTypeID)GetProcAddress(g_cf, "CFDictionaryGetTypeID");
	pCFBooleanGetTypeID=(t_CFBooleanGetTypeID)GetProcAddress(g_cf, "CFBooleanGetTypeID");
	pCFArrayGetCount=(t_CFArrayGetCount)GetProcAddress(g_cf, "CFArrayGetCount");
	pCFArrayGetValueAtIndex=(t_CFArrayGetValueAtIndex)GetProcAddress(g_cf, "CFArrayGetValueAtIndex");
	pCFDictionaryGetValue=(t_CFDictionaryGetValue)GetProcAddress(g_cf, "CFDictionaryGetValue");
	pCFBooleanGetValue=(t_CFBooleanGetValue)GetProcAddress(g_cf, "CFBooleanGetValue");
	pCFDataCreate=(t_CFDataCreate)GetProcAddress(g_cf, "CFDataCreate");
	pCFDataGetBytePtr=(t_CFDataGetBytePtr)GetProcAddress(g_cf, "CFDataGetBytePtr");
	pCFDataGetLength=(t_CFDataGetLength)GetProcAddress(g_cf, "CFDataGetLength");
	pCFPropertyListCreateWithData=(t_CFPropertyListCreateWithData)GetProcAddress(g_cf, "CFPropertyListCreateWithData");
	pCFPropertyListCreateData=(t_CFPropertyListCreateData)GetProcAddress(g_cf, "CFPropertyListCreateData");
	pCFDictionaryCreateMutable=(t_CFDictionaryCreateMutable)GetProcAddress(g_cf, "CFDictionaryCreateMutable");
	pCFDictionarySetValue=(t_CFDictionarySetValue)GetProcAddress(g_cf, "CFDictionarySetValue");
	pCFDictionaryGetCount=(t_CFDictionaryGetCount)GetProcAddress(g_cf, "CFDictionaryGetCount");
	pCFDictionaryGetKeysAndValues=(t_CFDictionaryGetKeysAndValues)GetProcAddress(g_cf, "CFDictionaryGetKeysAndValues");
	pCFNumberGetTypeID=(t_CFNumberGetTypeID)GetProcAddress(g_cf, "CFNumberGetTypeID");
	pCFNumberGetValue=(t_CFNumberGetValue)GetProcAddress(g_cf, "CFNumberGetValue");
	g_cfKeyCb=GetProcAddress(g_cf, "kCFTypeDictionaryKeyCallBacks");
	g_cfValCb=GetProcAddress(g_cf, "kCFTypeDictionaryValueCallBacks");
	return pAMDeviceNotificationSubscribe && pAMDeviceConnect && pAMDeviceCopyValue &&
		pAFCConnectionOpen && pCFStringCreateWithCString && pCFRunLoopRun;
}

static BOOL LoadAppleDlls()
{
	if (g_loaded)
		return g_md!=NULL;
	g_loaded=TRUE;
	if (!g_appleCsInit) {
		InitializeCriticalSection(&g_appleCs);
		g_appleCsInit=TRUE;
	}
	if (!g_afcIoCsInit) {
		InitializeCriticalSection(&g_afcIoCs);
		g_afcIoCsInit=TRUE;
	}
	if (!g_noteCsInit) {
		InitializeCriticalSection(&g_noteCs);
		g_noteCsInit=TRUE;
	}

	WCHAR pkg[MAX_PATH], dest[MAX_PATH];
	pkg[0]=0; dest[0]=0;
	if (FindApplePackage(pkg, MAX_PATH))
		StageAppleDlls(pkg, dest, MAX_PATH);

	HMODULE k32=GetModuleHandleW(L"kernel32.dll");
	typedef PVOID (WINAPI *t_AddDllDirectory)(PCWSTR);
	t_AddDllDirectory pAdd=(t_AddDllDirectory)GetProcAddress(k32, "AddDllDirectory");
	if (pAdd && dest[0])
		pAdd(dest);

	WCHAR path[MAX_PATH];
	if (dest[0]) {
		swprintf_s(path, countof(path), L"%s\\CoreFoundation.dll", dest);
		g_cf=LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
		swprintf_s(path, countof(path), L"%s\\MobileDevice.dll", dest);
		g_md=LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	}
	if (!g_md) {
		WCHAR pf[MAX_PATH], mds[MAX_PATH];
		GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
		swprintf_s(mds, countof(mds), L"%s\\Common Files\\Apple\\Mobile Device Support\\iTunesMobileDevice.dll", pf);
		if (FileExistsW(mds))
			g_md=LoadLibraryExW(mds, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	}
	if (!g_cf || !g_md)
		return FALSE;
	if (g_md) {
		GetModuleFileNameW(g_md, g_mdLoadedPath, MAX_PATH);
		DWORD fMS=0, fLS=0, pMS=0, pLS=0;
		if (DllResourceVersion(g_mdLoadedPath, &fMS, &fLS, &pMS, &pLS))
			swprintf_s(g_mdLoadedVersion, countof(g_mdLoadedVersion), L"%u.%u.%u.%u", HIWORD(fMS), LOWORD(fMS), HIWORD(fLS), LOWORD(fLS));
		else
			wcslcpy(g_mdLoadedVersion, L"1.0.0.0", countof(g_mdLoadedVersion));
	}
	if (!BindAppleProcs())
		return FALSE;
	if (!g_wsa) {
		WSADATA wd;
		if (WSAStartup(MAKEWORD(2, 2), &wd)==0)
			g_wsa=TRUE;
	}

	g_loopReady=CreateEventW(NULL, TRUE, FALSE, NULL);
	g_loopThread=CreateThread(NULL, 0, AppleLoopThread, NULL, 0, NULL);
	if (!g_loopThread)
		return FALSE;
	WaitForSingleObject(g_loopReady, 2000);
	for (int i=0;i<20 && g_nphones==0;i++)
		Sleep(50);
	return TRUE;
}

void AppleMdInit(void)
{
	LoadAppleDlls();
}

BOOL AppleMdGetDllInfo(WCHAR* path, int pathcch, WCHAR* version, int vercch)
{
	AppleLock();
	BOOL ok=(g_md!=NULL);
	if (ok) {
		if (path && pathcch>0) wcslcpy(path, g_mdLoadedPath, pathcch);
		if (version && vercch>0) wcslcpy(version, g_mdLoadedVersion, vercch);
	} else {
		WCHAR pkg[MAX_PATH];
		if (FindApplePackage(pkg, MAX_PATH)) {
			if (path && pathcch>0) wcslcpy(path, pkg, pathcch);
			if (version && vercch>0) wcslcpy(version, L"пакет найден, dll не загружен", vercch);
		}
	}
	AppleUnlock();
	return ok;
}

static void MdLog(const char* line);

static void ShutdownClosePhones(void)
{
	for (int i=0;i<g_nphones;i++) {
		g_phones[i].xferGone=FALSE;
		ClosePhone(&g_phones[i]);
	}
	g_nphones=0;
}

void AppleMdShutdown(void)
{
	InterlockedExchange(&g_loopStop, 1);
	if (g_runLoop && pCFRunLoopStop)
		pCFRunLoopStop(g_runLoop);
	if (g_notify && pAMDeviceNotificationUnsubscribe) {
		pAMDeviceNotificationUnsubscribe(g_notify);
		g_notify=NULL;
	}
	if (g_loopThread) {
		WaitForSingleObject(g_loopThread, 2000);
		CloseHandle(g_loopThread);
		g_loopThread=NULL;
	}
	if (g_loopReady) {
		CloseHandle(g_loopReady);
		g_loopReady=NULL;
	}
	/* A copy releases AppleLock around the read. Wait outside the
	   section so it can finish and drop its counter. Do not delete
	   the section while that thread can still enter it. */
	DWORD t0=GetTickCount();
	for (;;) {
		AppleLock();
		BOOL busy=AnyXferBusy() || AnyPanicBusy() || g_afcIoUsers!=0;
		AppleUnlock();
		if (!busy)
			break;
		if (GetTickCount()-t0>=30000)
			break;
		Sleep(50);
	}
	AppleLock();
	BOOL xferBusy=AnyXferBusy() || AnyPanicBusy();
	BOOL ioBusy=g_afcIoUsers!=0;
	if (!xferBusy && !ioBusy) {
		ShutdownClosePhones();
		SweepGonePhones();
	} else {
		for (int i=0;i<g_nphones;i++) {
			if (PhoneXferBusy(&g_phones[i]) || g_phones[i].panicBusy)
				g_phones[i].xferGone=TRUE;
			else if (!ioBusy)
				ClosePhone(&g_phones[i]);
			/* A listing holds the shared I/O lock and still uses the connection after the read returns. */
		}
	}
	AppleUnlock();
	if (xferBusy || ioBusy) {
		MdLog("shutdown: transfer still active, keeping lock");
		return;
	}
	ApplePhotosShutdown();
	if (!g_appleCsInit)
		return;
	AppleLock();
	if (AnyXferBusy() || AnyPanicBusy() || g_afcIoUsers!=0) {
		AppleUnlock();
		MdLog("shutdown: transfer still active, keeping lock");
		return;
	}
	InterlockedExchange(&g_appleCsInit, FALSE);
	AppleUnlock();
	DWORD tw=GetTickCount();
	while (g_appleUsers!=0 && (GetTickCount()-tw)<2000)
		Sleep(1);
	if (g_appleUsers!=0) {
		InterlockedExchange(&g_appleCsInit, TRUE);
		MdLog("shutdown: apple lock still held");
		return;
	}
	DeleteCriticalSection(&g_appleCs);
	/* shortcut: the AFC section stays for the process, a listing can still enter it after unload starts. */
	if (g_noteCsInit) {
		DeleteCriticalSection(&g_noteCs);
		g_noteCsInit=FALSE;
	}
}

int AppleMdCount(void)
{
	AppleLock();
	int n=g_nphones;
	AppleUnlock();
	return n;
}

BOOL AppleMdGetName(int index, WCHAR* name, int cch)
{
	if (!name)
		return FALSE;
	AppleLock();
	BOOL ok=index>=0 && index<g_nphones;
	if (ok)
		wcslcpy(name, g_phones[index].name, cch);
	AppleUnlock();
	return ok;
}

BOOL AppleMdIsDeviceName(LPCWSTR name)
{
	if (!name)
		return FALSE;
	AppleLock();
	BOOL r=FindPhoneByName(name)!=NULL;
	AppleUnlock();
	return r;
}

/* Column mode asks Free, Capacity and Battery per cell. Each FillInfo
   opens lockdown and copies dozens of keys. One PluginDeviceInfo per
   device name lasts 10 seconds, including an empty fill, so a column
   pass is a single lockdown. The properties dialog shares this cache. */
#define APPLE_INFO_CACHE_MS (10*1000)
struct AppleInfoCache {
	WCHAR name[128];
	DWORD tick;
	PluginDeviceInfo info;
};
static AppleInfoCache g_infoCache[APPLE_MAX];

static BOOL InfoCacheCopy(LPCWSTR name, PluginDeviceInfo* info)
{
	if (!name || !name[0])
		return FALSE;
	DWORD now=GetTickCount();
	for (int i=0;i<APPLE_MAX;i++) {
		AppleInfoCache* c=&g_infoCache[i];
		if (!c->tick || !c->name[0])
			continue;
		if (_wcsicmp(c->name, name)!=0)
			continue;
		if ((now-c->tick)<APPLE_INFO_CACHE_MS) {
			*info=c->info;
			return TRUE;
		}
		return FALSE;
	}
	return FALSE;
}

static void InfoCacheStore(LPCWSTR name, const PluginDeviceInfo* info)
{
	if (!name || !name[0] || !info)
		return;
	DWORD now=GetTickCount();
	if (!now)
		now=1;
	int match=-1, empty=-1, oldest=0;
	DWORD oldestAge=0;
	for (int i=0;i<APPLE_MAX;i++) {
		AppleInfoCache* c=&g_infoCache[i];
		if (!c->tick || !c->name[0]) {
			if (empty<0)
				empty=i;
			continue;
		}
		if (_wcsicmp(c->name, name)==0)
			match=i;
		DWORD age=now-c->tick;
		if (age>=oldestAge) {
			oldestAge=age;
			oldest=i;
		}
	}
	int slot=match>=0 ? match : (empty>=0 ? empty : oldest);
	AppleInfoCache* c=&g_infoCache[slot];
	wcslcpy(c->name, name, 128);
	c->tick=now;
	c->info=*info;
}

static void InfoCacheClear(LPCWSTR name)
{
	if (!name || !name[0])
		return;
	for (int i=0;i<APPLE_MAX;i++) {
		if (_wcsicmp(g_infoCache[i].name, name)==0) {
			memset(&g_infoCache[i], 0, sizeof(g_infoCache[i]));
			break;
		}
	}
}

static BOOL PanicFailCooling(const ApplePhone* p);
static BOOL RefreshApps(ApplePhone* p);
static BOOL EnsureAppAfc(ApplePhone* p, LPCWSTR appName, BOOL preferDocuments, BOOL skipDocuments);
static BOOL EnsurePanicAfc(ApplePhone* p);

static void FillAppleDiagnostics(const ApplePhone* p, PluginDeviceInfo* info)
{
	if (!p || !info)
		return;
	info->applePaired=p->lastPaired;
	info->appleLockdown=p->session ? 1 : (p->lastLockdownErr!=0 ? 0 : -1);
	info->appleAfc=p->afc ? 1 : (p->lastAfcErr > 0 ? 0 : -1);
	info->appleHouseArrest=p->appAfc ? 1 : (p->lastHouseArrestErr > 0 ? 0 : -1);
	if (p->panicBusy)
		info->appleLogs=2;
	else if (PanicFailCooling(p))
		info->appleLogs=3;
	else if (p->panicAfc)
		info->appleLogs=1;
	else if (p->lastPanicErr > 0)
		info->appleLogs=0;
	else
		info->appleLogs=-1;

	if (p->afc)
		info->appleUnlocked=1;
	else if (p->session && p->lastAfcErr > 0)
		info->appleUnlocked=0;
	else
		info->appleUnlocked=-1;

	wcslcpy(info->lastErrorOp, p->lastErrorOp, countof(info->lastErrorOp));
	wcslcpy(info->lastErrorTime, p->lastErrorTime, countof(info->lastErrorTime));
	info->lastErrorCode=p->lastErrorCode;
	wcslcpy(info->lastErrorMsg, p->lastErrorMsg, countof(info->lastErrorMsg));
}

BOOL AppleMdFillInfoEx(LPCWSTR deviceName, PluginDeviceInfo* info, BOOL activeDiagnose)
{
	if (!info || !deviceName)
		return FALSE;
	memset(info, 0, sizeof(*info));
	info->battery=-1;
	info->powerSource=-1;
	info->batteryHealth=-1;
	info->batteryCycles=-1;
	info->hasConnectionInfo=TRUE;
	info->isApple=TRUE;
	info->isDiagnose=activeDiagnose;
	info->applePaired=-1;
	info->appleLockdown=-1;
	info->appleAfc=-1;
	info->appleHouseArrest=-1;
	info->appleLogs=-1;
	info->appleUnlocked=-1;

	AppleLock();
	info->mdDllLoaded=(g_mdLoadedPath[0]!=0);
	wcslcpy(info->mdDllPath, g_mdLoadedPath, countof(info->mdDllPath));
	wcslcpy(info->mdDllVersion, g_mdLoadedVersion, countof(info->mdDllVersion));

	if (!activeDiagnose && InfoCacheCopy(deviceName, info)) {
		info->hasConnectionInfo=TRUE;
		info->isApple=TRUE;
		info->isDiagnose=FALSE;
		info->mdDllLoaded=(g_mdLoadedPath[0]!=0);
		wcslcpy(info->mdDllPath, g_mdLoadedPath, countof(info->mdDllPath));
		wcslcpy(info->mdDllVersion, g_mdLoadedVersion, countof(info->mdDllVersion));
		ApplePhone* p=FindPhoneByName(deviceName);
		if (p)
			FillAppleDiagnostics(p, info);
		AppleUnlock();
		return TRUE;
	}

	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		AppleUnlock();
		return FALSE;
	}

	int phoneIdx=(int)(p-g_phones);
	WCHAR phoneKey[80];
	PhoneKey(p, phoneKey, 80);

	wcslcpy(info->manufacturer, L"Apple", 128);
	if (p->ios[0] && p->build[0])
		swprintf_s(info->firmware, countof(info->firmware), L"%s (%s)", p->ios, p->build);
	else if (p->ios[0])
		wcslcpy(info->firmware, p->ios, 128);
	wcslcpy(info->protocol, L"Apple Mobile Device (AFC)", 80);
	wcslcpy(info->os, L"iOS", 40);
	if (p->ios[0])
		swprintf_s(info->os, countof(info->os), L"iOS %s", p->ios);

	/* Pin the phone across I/O so disconnect does not compact g_phones under p.
	   Never call StartService / house_arrest / crashreport while holding AppleLock:
	   CFRunLoop callbacks need the same lock. */
	XferAddKind(p, 1, 1);
	AppleUnlock();

	if (activeDiagnose) {
		EnsureLockdown(p);
		if (p->session) {
			EnsureSession(p);
			RefreshApps(p);
			if (p->napps>0)
				EnsureAppAfc(p, p->apps[0].name, FALSE, FALSE);
			EnsurePanicAfc(p);
		}
	} else {
		if (!p->session)
			EnsureLockdown(p);
	}

	/* Prefer human MarketingName when lockdown provides it; else ProductType. */
	CopyValue(p->dev, "MarketingName", info->model, 128);
	if (!info->model[0])
		wcslcpy(info->model, p->product[0] ? p->product : p->name, 128);

	CopyValue(p->dev, "SerialNumber", info->serial, 64);
	CopyValue(p->dev, "InternationalMobileEquipmentIdentity", info->imei, 64);
	CopyValue(p->dev, "InternationalMobileEquipmentIdentity2", info->imei2, 64);

	static const char* batDom="com.apple.mobile.battery";
	int bat=CopyValueInt(p->dev, NULL, "BatteryCurrentCapacity");
	if (bat<0 || bat>100)
		bat=CopyValueInt(p->dev, batDom, "BatteryCurrentCapacity");
	if (bat>=0 && bat<=100)
		info->battery=bat;

	/* CycleCount вЂ” omit if missing. Tried also BatteryCycleCount (not used if absent). */
	int cycles=CopyValueInt(p->dev, batDom, "CycleCount");
	if (cycles<0)
		cycles=CopyValueInt(p->dev, batDom, "BatteryCycleCount");
	if (cycles>=0)
		info->batteryCycles=cycles;

	int directHealth=CopyValueInt(p->dev, batDom, "MaximumCapacityPercent");
	if (directHealth<0 || directHealth>100)
		directHealth=CopyValueInt(p->dev, batDom, "BatteryHealth");
	if (directHealth<0 || directHealth>100)
		directHealth=CopyValueInt(p->dev, batDom, "GasGaugeBatteryHealth");
	if (directHealth>=0 && directHealth<=100)
		info->batteryHealth=directHealth;
	else {
		ULONGLONG design=0, maxc=0;
		CopyValueU64(p->dev, batDom, "DesignCapacity", &design);
		if (!CopyValueU64(p->dev, batDom, "AppleRawMaxCapacity", &maxc))
			if (!CopyValueU64(p->dev, batDom, "NominalChargeCapacity", &maxc))
				CopyValueU64(p->dev, batDom, "MaxCapacity", &maxc);
		info->designCapacity=design;
		info->maxCapacity=maxc;
		if (design>0 && maxc>0) {
			double pct=100.0*(double)maxc/(double)design;
			int h=(int)(pct+0.5);
			if (h<0) h=0;
			if (h>100) h=100;
			info->batteryHealth=h;
		}
	}

	ULONGLONG cap=0, freeb=0;
	BOOL sawAfcFree=FALSE;
	if (p->afc && pAFCDeviceInfoOpen && pAFCKeyValueRead) {
		afc_dictionary dict=NULL;
		if (pAFCDeviceInfoOpen(p->afc, &dict)==0 && dict) {
			for (;;) {
				char *k=NULL, *v=NULL;
				if (!AfcDictNext(dict, &k, &v))
					break;
				if (!v)
					continue;
				if (!strcmp(k, "FSTotalBytes"))
					cap=_strtoui64(v, NULL, 10);
				else if (!strcmp(k, "FSFreeBytes")) {
					freeb=_strtoui64(v, NULL, 10);
					sawAfcFree=TRUE;
				}
			}
			AfcDictClose(dict);
		}
	}

	/* disk_usage (+ .factory fallback). Photo/app keys tried if present. */
	static const char* diskDom="com.apple.disk_usage";
	static const char* diskFactory="com.apple.disk_usage.factory";
	ULONGLONG totalDisk=0, dataCap=0, totalAvail=0, amountAvail=0, sysCap=0, sysAvail=0;
	ULONGLONG photo=0, apps=0;
	BOOL haveTotal=FALSE, haveAmount=FALSE;
	CopyValueU64(p->dev, diskDom, "TotalDiskCapacity", &totalDisk);
	if (!totalDisk)
		CopyValueU64(p->dev, diskFactory, "TotalDiskCapacity", &totalDisk);
	CopyValueU64(p->dev, diskDom, "TotalDataCapacity", &dataCap);
	if (!dataCap)
		CopyValueU64(p->dev, diskFactory, "TotalDataCapacity", &dataCap);
	haveTotal=CopyValueU64(p->dev, diskDom, "TotalDataAvailable", &totalAvail);
	if (!haveTotal)
		haveTotal=CopyValueU64(p->dev, diskFactory, "TotalDataAvailable", &totalAvail);
	haveAmount=CopyValueU64(p->dev, diskDom, "AmountDataAvailable", &amountAvail);
	if (!haveAmount)
		haveAmount=CopyValueU64(p->dev, diskFactory, "AmountDataAvailable", &amountAvail);
	CopyValueU64(p->dev, diskDom, "TotalSystemCapacity", &sysCap);
	if (!sysCap)
		CopyValueU64(p->dev, diskFactory, "TotalSystemCapacity", &sysCap);
	CopyValueU64(p->dev, diskDom, "TotalSystemAvailable", &sysAvail);
	if (!sysAvail)
		CopyValueU64(p->dev, diskFactory, "TotalSystemAvailable", &sysAvail);
	if (!CopyValueU64(p->dev, diskDom, "PhotoDataUsage", &photo))
		if (!CopyValueU64(p->dev, diskDom, "PhotoUsage", &photo))
			CopyValueU64(p->dev, diskFactory, "PhotoDataUsage", &photo);
	if (!CopyValueU64(p->dev, diskDom, "MobileApplicationUsage", &apps))
		if (!CopyValueU64(p->dev, diskDom, "AppUsage", &apps))
			CopyValueU64(p->dev, diskFactory, "MobileApplicationUsage", &apps);

	ULONGLONG userFree=0;
	if (haveAmount)
		userFree=amountAvail;
	else if (sawAfcFree)
		userFree=freeb;
	else if (haveTotal)
		userFree=totalAvail;
	info->totalDisk=totalDisk;
	info->dataCapacity=dataCap;
	info->dataAvailable=haveTotal ? totalAvail : userFree;
	info->purgeable=(haveTotal && totalAvail>userFree) ? (totalAvail-userFree) : 0;
	info->systemCapacity=sysCap;
	info->systemAvailable=sysAvail;
	info->photoUsage=photo;
	info->appUsage=apps;

	ULONGLONG showCap=totalDisk ? totalDisk : cap;
	if (!showCap && dataCap)
		showCap=dataCap;
	if ((showCap || userFree || haveAmount || sawAfcFree) && info->nstor<DEVICE_INFO_MAX_STOR) {
		int n=info->nstor;
		wcslcpy(info->stor[n].name, L"iPhone", 80);
		info->stor[n].capacityBytes=showCap;
		info->stor[n].freeBytes=userFree;
		info->nstor++;
	}
	AppleLock();
	p=PhoneAfterUnlock(phoneIdx, phoneKey);
	if (p) {
		FillAppleDiagnostics(p, info);
		if (!activeDiagnose)
			InfoCacheStore(deviceName, info);
		XferAddKind(p, 1, -1);
		SweepGonePhones();
	} else if (phoneIdx>=0 && phoneIdx<g_nphones) {
		XferAddKind(&g_phones[phoneIdx], 1, -1);
		SweepGonePhones();
	}
	AppleUnlock();
	return p!=NULL;
}

BOOL AppleMdFillInfo(LPCWSTR deviceName, PluginDeviceInfo* info)
{
	return AppleMdFillInfoEx(deviceName, info, FALSE);
}
static void ToUtf8Slash(LPCWSTR w, char* u, int cch)
{
	if (!u || cch<=0)
		return;
	WideToUtf8(w ? w : L"", u, cch);
	u[cch-1]=0;
	for (int i=0; i<cch-1 && u[i]; i++) {
		if (u[i]=='\\')
			u[i]='/';
	}
}

static void StripSlash(WCHAR* s)
{
	size_t n=wcslen(s);
	while (n>0 && s[n-1]=='\\') {
		s[n-1]=0;
		n--;
	}
}

static int ParseAppleRel(LPCWSTR rel, WCHAR* appOut, int appcch, char* afcOut, int afccch)
{
	if (appOut && appcch>0)
		appOut[0]=0;
	if (afcOut && afccch>0)
		afcOut[0]=0;
	WCHAR buf[wdirtypemax];
	wcslcpy(buf, rel ? rel : L"", wdirtypemax);
	StripSlash(buf);
	WCHAR* p=buf;
	if (p[0]=='\\')
		p++;
	if (!p[0])
		return AR_ROOT;

	WCHAR* slash=wcschr(p, '\\');
	WCHAR first[128];
	if (slash) {
		*slash=0;
		wcslcpy(first, p, 128);
	} else
		wcslcpy(first, p, 128);

	int res=AR_ROOT;
	if (_wcsicmp(first, APPLE_PHOTOS)==0) {
		if (!slash || !slash[1])
			res=AR_PHOTOS;
		else {
			ToUtf8Slash(slash+1, afcOut, afccch);
			res=AR_PHOTOS_REL;
		}
	} else if (_wcsicmp(first, L"DCIM")==0) {
		if (!slash || !slash[1]) {
			if (afcOut && afccch>0)
				AfcCopyStr(afcOut, (size_t)afccch, "DCIM");
			res=AR_DCIM_RAW;
		} else {
			ToUtf8Slash(rel, afcOut, afccch);
			res=AR_DCIM_RAW;
		}
	} else if (_wcsicmp(first, APPLE_APPS)==0) {
		if (!slash || !slash[1])
			res=AR_APPS;
		else {
			WCHAR* s2=wcschr(slash+1, '\\');
			if (!s2) {
				if (appOut)
					wcslcpy(appOut, slash+1, appcch);
				if (afcOut)
					afcOut[0]=0;
				res=AR_APP;
			} else {
				*s2=0;
				if (appOut)
					wcslcpy(appOut, slash+1, appcch);
				ToUtf8Slash(s2+1, afcOut, afccch);
				res=AR_APP_REL;
			}
		}
	} else if (_wcsicmp(first, APPLE_PANICS)==0 || _wcsicmp(first, L"Panic Logs")==0) {
		/* Old Total Commander paths still say "Panic Logs". */
		if (!slash || !slash[1])
			res=AR_PANICS;
		else {
			ToUtf8Slash(slash+1, afcOut, afccch);
			res=AR_PANICS_REL;
		}
	} else {
		ToUtf8Slash(p, afcOut, afccch);
		if (afcOut && afccch>0)
			AfcPrepend(afcOut, (size_t)afccch, "DCIM/");
		res=AR_DCIM_RAW;
	}

	if (afcOut && afcOut[0] && AfcPathHasDotDot(afcOut))
		return AR_INVALID;
	if (appOut && appOut[0] && (wcscmp(appOut, L"..")==0 || wcsstr(appOut, L"..")))
		return AR_INVALID;
	return res;
}

static void FillDirFd(LPCWSTR name, WIN32_FIND_DATAW* fd)
{
	memset(fd, 0, sizeof(*fd));
	wcslcpy(fd->cFileName, name, MAX_PATH);
	fd->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
	fd->ftLastWriteTime.dwHighDateTime=FT_NO_TIME_HIGH;
	fd->ftLastWriteTime.dwLowDateTime=FT_NO_TIME_LOW;
}

static void SanitizeName(WCHAR* s)
{
	for (; *s; s++) {
		if (*s=='\\' || *s=='/' || *s==':' || *s=='*' || *s=='?' ||
			*s=='"' || *s=='<' || *s=='>' || *s=='|')
			*s='_';
	}
}

static BOOL SockSendAll(int sock, const void* data, int n)
{
	const char* p=(const char*)data;
	while (n>0) {
		int s=send(sock, p, n, 0);
		if (s<=0)
			return FALSE;
		p+=s;
		n-=s;
	}
	return TRUE;
}

static DWORD g_plistRecvMs=8000;

static BOOL SockRecvAll(int sock, void* data, int n)
{
	char* p=(char*)data;
	DWORD t=g_plistRecvMs ? g_plistRecvMs : 8000;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (char*)&t, sizeof(t));
	while (n>0) {
		int r=recv(sock, p, n, 0);
		if (r<=0)
			return FALSE;
		p+=r;
		n-=r;
	}
	return TRUE;
}

static BOOL PlistSendXml(int sock, const char* xml)
{
	int n=(int)strlen(xml);
	unsigned int be=htonl((unsigned int)n);
	if (!SockSendAll(sock, &be, 4))
		return FALSE;
	return SockSendAll(sock, xml, n);
}

static CFTypeRef PlistRecv(int sock)
{
	unsigned int be=0;
	if (!SockRecvAll(sock, &be, 4))
		return NULL;
	unsigned int n=ntohl(be);
	if (n==0 || n>8*1024*1024)
		return NULL;
	char* buf=(char*)malloc(n+1);
	if (!buf)
		return NULL;
	if (!SockRecvAll(sock, buf, (int)n)) {
		free(buf);
		return NULL;
	}
	buf[n]=0;
	CFTypeRef pl=NULL;
	if (pCFDataCreate && pCFPropertyListCreateWithData) {
		CFDataRef d=pCFDataCreate(NULL, (const unsigned char*)buf, (CFIndex)n);
		if (d) {
			pl=pCFPropertyListCreateWithData(NULL, d, 0, NULL, NULL);
			pCFRelease(d);
		}
	}
	free(buf);
	return pl;
}

static CFTypeRef DictGet(CFTypeRef d, const char* key)
{
	if (!d || !pCFDictionaryGetValue || !pCFGetTypeID || !pCFDictionaryGetTypeID)
		return NULL;
	if (pCFGetTypeID(d)!=pCFDictionaryGetTypeID())
		return NULL;
	CFStringRef k=CfStr(key);
	if (!k)
		return NULL;
	CFTypeRef v=pCFDictionaryGetValue((CFDictionaryRef)d, k);
	pCFRelease(k);
	return v;
}

static BOOL DictStr(CFTypeRef d, const char* key, WCHAR* out, int cch)
{
	out[0]=0;
	CFTypeRef v=DictGet(d, key);
	if (!v || !pCFGetTypeID || !pCFStringGetTypeID)
		return FALSE;
	if (pCFGetTypeID(v)!=pCFStringGetTypeID())
		return FALSE;
	CfToWide((CFStringRef)v, out, cch);
	return out[0]!=0;
}

static BOOL DictTruthy(CFTypeRef d, const char* key)
{
	CFTypeRef v=DictGet(d, key);
	if (!v || !pCFGetTypeID)
		return FALSE;
	CFTypeID t=pCFGetTypeID(v);
	if (pCFBooleanGetTypeID && t==pCFBooleanGetTypeID())
		return pCFBooleanGetValue && pCFBooleanGetValue((CFBooleanRef)v)!=0;
	if (pCFNumberGetTypeID && pCFNumberGetValue && t==pCFNumberGetTypeID()) {
		int n=0;
		if (pCFNumberGetValue(v, kCFNumberIntType, &n))
			return n!=0;
		if (pCFNumberGetValue(v, kCFNumberSInt32Type, &n))
			return n!=0;
		return FALSE;
	}
	if (pCFStringGetTypeID && t==pCFStringGetTypeID()) {
		WCHAR s[16];
		CfToWide((CFStringRef)v, s, 16);
		return s[0]==L'1' || !_wcsicmp(s, L"true") || !_wcsicmp(s, L"YES");
	}
	return TRUE;
}

static BOOL PlistSendBytes(int sock, const void* bytes, int n)
{
	unsigned int be=htonl((unsigned int)n);
	if (!SockSendAll(sock, &be, 4))
		return FALSE;
	return SockSendAll(sock, bytes, n);
}

static BOOL PlistSendCF(int sock, CFTypeRef plist, BOOL binary)
{
	if (!plist || !pCFPropertyListCreateData || !pCFDataGetBytePtr || !pCFDataGetLength)
		return FALSE;
	CFDataRef data=pCFPropertyListCreateData(NULL, plist, binary ? 200 : 100, 0, NULL);
	if (!data)
		return FALSE;
	int n=(int)pCFDataGetLength(data);
	const unsigned char* b=pCFDataGetBytePtr(data);
	BOOL ok=n>0 && b && PlistSendBytes(sock, b, n);
	pCFRelease(data);
	return ok;
}

static CFMutableDictionaryRef DictNew(void)
{
	if (!pCFDictionaryCreateMutable || !g_cfKeyCb || !g_cfValCb)
		return NULL;
	return pCFDictionaryCreateMutable(NULL, 0, g_cfKeyCb, g_cfValCb);
}

static void DictSetCStr(CFMutableDictionaryRef d, const char* k, const char* v)
{
	if (!d || !pCFDictionarySetValue)
		return;
	CFStringRef ck=CfStr(k);
	CFStringRef cv=CfStr(v);
	if (ck && cv)
		pCFDictionarySetValue(d, ck, cv);
	if (ck) pCFRelease(ck);
	if (cv) pCFRelease(cv);
}

static BOOL DictHasKey(CFTypeRef d, const char* key)
{
	return DictGet(d, key)!=NULL;
}

static void NoteShareFlag(CFTypeRef d, const char* key, BOOL* known, BOOL* on)
{
	if (!d || !known || !on || !DictHasKey(d, key))
		return;
	*known=TRUE;
	if (DictTruthy(d, key))
		*on=TRUE;
}

static void AddAppFromDict(ApplePhone* p, CFTypeRef app)
{
	if (!p || !app || p->napps>=APPLE_MAX_APPS)
		return;
	WCHAR id[160], name[128];
	if (!DictStr(app, "CFBundleIdentifier", id, 160) || !id[0])
		return;
	if (!DictStr(app, "CFBundleDisplayName", name, 128) || !name[0])
		DictStr(app, "CFBundleName", name, 128);
	if (!name[0])
		wcslcpy(name, id, 128);
	SanitizeName(name);
	char bundle[160];
	WideToUtf8(id, bundle, 160);
	for (int i=0;i<p->napps;i++) {
		if (_stricmp(p->apps[i].bundle, bundle)==0)
			return;
	}
	WCHAR unique[128];
	wcslcpy(unique, name, 128);
	int extra=2;
	for (;;) {
		BOOL clash=FALSE;
		for (int i=0;i<p->napps;i++) {
			if (_wcsicmp(p->apps[i].name, unique)==0) {
				clash=TRUE;
				break;
			}
		}
		if (!clash)
			break;
		swprintf_s(unique, countof(unique), L"%s (%d)", name, extra++);
	}
	AppleApp* a=&p->apps[p->napps++];
	memset(a, 0, sizeof(*a));
	wcslcpy(a->name, unique, 128);
	strcpy_s(a->bundle, bundle);
	BOOL known=FALSE, share=FALSE, inplace=FALSE;
	NoteShareFlag(app, "UIFileSharingEnabled", &known, &share);
	NoteShareFlag(app, "UISupportsDocumentBrowser", &known, &share);
	NoteShareFlag(app, "LSSupportsOpeningDocumentsInPlace", &known, &inplace);
	CFTypeRef info=DictGet(app, "Info");
	if (info) {
		NoteShareFlag(info, "UIFileSharingEnabled", &known, &share);
		NoteShareFlag(info, "UISupportsDocumentBrowser", &known, &share);
		NoteShareFlag(info, "LSSupportsOpeningDocumentsInPlace", &known, &inplace);
	}
	a->sharing=share;
	a->inplace=inplace;
	a->shareKnown=known;
}

static int CmpApps(const void* a, const void* b)
{
	const AppleApp* x=(const AppleApp*)a;
	const AppleApp* y=(const AppleApp*)b;
	return _wcsicmp(x->name, y->name);
}

static BOOL HouseArrest(ApplePhone* p, const char* bundle, const char* command, int* sock, void** service);
static BOOL AppDocumentsOpen(ApplePhone* p, const char* bundle, afc_connection* outConn, int* outSock, BOOL* docsOnly, char* rootOut, int rootCch, BOOL skipDocuments);

/* LogLevel in mobiledevices.ini [MobileDevices], read by PluginLogLevel.
   0 errors only (default). 1 also one outcome line. 2 every probe,
   including a house_arrest attempt that is expected to fail over. */
static void MdLogAt(int level, const char* line)
{
	char path[MAX_PATH];
	DWORD n;
	FILE* f=NULL;
	SYSTEMTIME st;
	if (!line || !line[0] || level>PluginLogLevel())
		return;
	n=GetTempPathA(MAX_PATH, path);
	if (!n || n>=MAX_PATH-20)
		return;
	strcat_s(path, "mobiledevices.log");
	/* shortcut: log grows across sessions, trim %TEMP%\mobiledevices.log when it gets large. */
	if (fopen_s(&f, path, "a")!=0 || !f)
		return;
	GetLocalTime(&st);
	fprintf(f, "[%02u:%02u:%02u.%03u] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, line);
	fclose(f);
}

static void MdLog(const char* line)
{
	MdLogAt(0, line);
}

static void MdTrace(const char* line)
{
	MdLogAt(2, line);
}

static void AddLookupDict(ApplePhone* p, CFTypeRef dict)
{
	if (!p || !dict || !pCFGetTypeID || !pCFDictionaryGetTypeID || !pCFDictionaryGetCount || !pCFDictionaryGetKeysAndValues)
		return;
	if (pCFGetTypeID(dict)!=pCFDictionaryGetTypeID())
		return;
	CFIndex cnt=pCFDictionaryGetCount((CFDictionaryRef)dict);
	if (cnt<=0 || cnt>8192)
		return;
	const void** vals=(const void**)calloc((size_t)cnt, sizeof(void*));
	if (!vals)
		return;
	pCFDictionaryGetKeysAndValues((CFDictionaryRef)dict, NULL, vals);
	for (CFIndex i=0;i<cnt;i++)
		AddAppFromDict(p, (CFTypeRef)vals[i]);
	free(vals);
}

static void ReadInstallProxy(ApplePhone* p, int sock, const char* xml, const char* listKey)
{
	if (!PlistSendXml(sock, xml))
		return;
	for (int n=0;n<4096;n++) {
		CFTypeRef pl=PlistRecv(sock);
		if (!pl)
			break;
		WCHAR status[64];
		DictStr(pl, "Status", status, 64);
		CFTypeRef list=DictGet(pl, listKey);
		if (list && pCFGetTypeID && pCFArrayGetTypeID &&
			pCFGetTypeID(list)==pCFArrayGetTypeID()) {
			CFIndex cnt=pCFArrayGetCount((CFArrayRef)list);
			for (CFIndex i=0;i<cnt;i++)
				AddAppFromDict(p, pCFArrayGetValueAtIndex((CFArrayRef)list, i));
		} else if (list) {
			AddLookupDict(p, list);
		}
		BOOL done=_wcsicmp(status, L"Complete")==0;
		pCFRelease(pl);
		if (done)
			break;
	}
}

static BOOL RefreshApps(ApplePhone* p)
{
	p->napps=0;
	if (!pCFPropertyListCreateWithData || !pCFArrayGetCount)
		return FALSE;
	int sock=0;
	if (!StartNamedService(p, "com.apple.mobile.installation_proxy", &sock))
		return FALSE;
	const char* browse=
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
		"<plist version=\"1.0\"><dict>"
		"<key>Command</key><string>Browse</string>"
		"<key>ClientOptions</key><dict>"
		"<key>ApplicationType</key><string>Any</string>"
		"</dict></dict></plist>";
	ReadInstallProxy(p, sock, browse, "CurrentList");
	closesocket(sock);
	sock=0;
	if (StartNamedService(p, "com.apple.mobile.installation_proxy", &sock)) {
		const char* lookup=
			"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
			"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
			"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
			"<plist version=\"1.0\"><dict>"
			"<key>Command</key><string>Lookup</string>"
			"<key>ClientOptions</key><dict>"
			"<key>ApplicationType</key><string>Any</string>"
			"</dict></dict></plist>";
		ReadInstallProxy(p, sock, lookup, "LookupResult");
		closesocket(sock);
	}

	AppleApp* raw=(AppleApp*)calloc(APPLE_MAX_APPS, sizeof(AppleApp));
	if (raw) {
		int nraw=p->napps;
		if (nraw>APPLE_MAX_APPS)
			nraw=APPLE_MAX_APPS;
		memcpy(raw, p->apps, nraw*sizeof(AppleApp));
		p->napps=0;
		/* Keep every non-Apple app. File Sharing flags are often missing,
		   so dropping on that flag hides folders that do contain files. */
		for (int i=0;i<nraw && p->napps<APPLE_MAX_APPS;i++) {
			if (_strnicmp(raw[i].bundle, "com.apple.", 10)==0)
				continue;
			p->apps[p->napps++]=raw[i];
		}
		free(raw);
	}
	if (p->napps>1)
		qsort(p->apps, p->napps, sizeof(p->apps[0]), CmpApps);
	return p->napps>0;
}

static AppleApp* FindAppByName(ApplePhone* p, LPCWSTR name)
{
	if (!p || !name)
		return NULL;
	for (int i=0;i<p->napps;i++) {
		if (_wcsicmp(p->apps[i].name, name)==0)
			return &p->apps[i];
	}
	return NULL;
}

static BOOL HouseArrestSend(int sock, const char* command, const char* bundle)
{
	/* XML first: the same framing already works for installation_proxy on this phone.
	   A binary plist that is only half-accepted leaves the socket out of AFC mode. */
	char xml[1024];
	if (_snprintf_s(xml, countof(xml), _TRUNCATE,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
		"<plist version=\"1.0\"><dict>"
		"<key>Command</key><string>%s</string>"
		"<key>Identifier</key><string>%s</string>"
		"</dict></plist>", command, bundle)>=0 && PlistSendXml(sock, xml))
		return TRUE;
	CFMutableDictionaryRef d=DictNew();
	if (!d)
		return FALSE;
	DictSetCStr(d, "Command", command);
	DictSetCStr(d, "Identifier", bundle);
	BOOL ok=PlistSendCF(sock, d, FALSE);
	if (!ok)
		ok=PlistSendCF(sock, d, TRUE);
	pCFRelease(d);
	return ok;
}

static BOOL StartHouseArrestSock(ApplePhone* p, int* sock, void** service)
{
	*sock=0;
	if (service)
		*service=NULL;
	if (!EnsureLockdown(p))
		return FALSE;
	CFStringRef svc=CfStr("com.apple.mobile.house_arrest");
	if (!svc)
		return FALSE;
	int s=0;
	/* Same path as installation_proxy. The SecureStart socket does not answer
	   a raw VendDocuments plist (no-reply, 8s each try). */
	if (pAMDeviceStartService && pAMDeviceStartService(p->dev, svc, &s, NULL)==0 && s) {
		pCFRelease(svc);
		*sock=s;
		return TRUE;
	}
	pCFRelease(svc);
	MdTrace("house startservice fail");
	return FALSE;
}

static BOOL HouseArrest(ApplePhone* p, const char* bundle, const char* command, int* sock, void** service)
{
	*sock=0;
	if (service)
		*service=NULL;
	if (!bundle || !bundle[0])
		return FALSE;
	if (!StartHouseArrestSock(p, sock, service))
		return FALSE;
	if (!HouseArrestSend(*sock, command, bundle)) {
		CloseAppleSock(sock);
		return FALSE;
	}
	g_plistRecvMs=1500;
	CFTypeRef pl=PlistRecv(*sock);
	g_plistRecvMs=8000;
	BOOL ok=FALSE;
	char note[160];
	note[0]=0;
	if (pl) {
		WCHAR err[80], status[80];
		DictStr(pl, "Error", err, 80);
		DictStr(pl, "Status", status, 80);
		ok=(err[0]==0) && (
			_wcsicmp(status, L"Complete")==0 ||
			_wcsicmp(status, L"Success")==0 ||
			_wcsicmp(status, L"Ready")==0);
		_snprintf_s(note, countof(note), _TRUNCATE, "house %s %s err=%ls status=%ls",
			command, bundle, err, status);
		pCFRelease(pl);
	} else {
		_snprintf_s(note, countof(note), _TRUNCATE, "house %s %s no-reply", command, bundle);
	}
	MdTrace(note);
	if (!ok)
		CloseAppleSock(sock);
	return ok;
}

static int SafeAfcFileOpen(afc_connection conn, const char* path, unsigned long long mode, afc_file_ref* ref)
{
	*ref=0;
	if (!pAFCFileRefOpen || !conn || !path || !path[0])
		return -1;
	int err=-1;
	__try {
		err=pAFCFileRefOpen(conn, path, mode, ref);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		*ref=0;
		err=-1;
	}
	if (err!=0)
		*ref=0;
	return err;
}

static int SafeAfcFileWrite(afc_connection conn, afc_file_ref ref, const void* buf, size_t n)
{
	if (!pAFCFileRefWrite || !conn || !buf || n==0)
		return -1;
	int err=-1;
	__try {
		err=pAFCFileRefWrite(conn, ref, buf, n);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		err=-1;
	}
	return err;
}

static void SafeAfcFileClose(afc_connection conn, afc_file_ref ref)
{
	if (!pAFCFileRefClose || !conn || !ref)
		return;
	__try {
		pAFCFileRefClose(conn, ref);
	} __except(EXCEPTION_EXECUTE_HANDLER) {}
}

static BOOL AfcHasDir(afc_connection conn, const char* name)
{
	if (!conn || !pAFCFileInfoOpen || !name || !name[0])
		return FALSE;
	afc_dictionary dict=NULL;
	int err=-1;
	__try {
		err=pAFCFileInfoOpen(conn, name, &dict);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		err=-1;
		dict=NULL;
	}
	if (err!=0 || !dict)
		return FALSE;
	AfcDictClose(dict);
	return TRUE;
}

static BOOL SafeAfcDirOpen(afc_connection conn, const char* path, afc_directory* dir)
{
	*dir=NULL;
	if (!conn || !pAFCDirectoryOpen || !path || !path[0])
		return FALSE;
	BOOL ok=FALSE;
	__try {
		if (pAFCDirectoryOpen(conn, path, dir)==0 && *dir)
			ok=TRUE;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		*dir=NULL;
		ok=FALSE;
	}
	return ok;
}

static BOOL OpenAfcDir(afc_connection conn, const char* path, afc_directory* dir)
{
	*dir=NULL;
	if (!conn || !path || !path[0])
		return FALSE;
	/* House arrest on current MobileDevice lists "/" and rejects ".". */
	if (strcmp(path, ".")==0 || strcmp(path, "/")==0)
		return SafeAfcDirOpen(conn, "/", dir) || SafeAfcDirOpen(conn, ".", dir);
	if (SafeAfcDirOpen(conn, path, dir))
		return TRUE;
	if (path[0]=='/')
		return SafeAfcDirOpen(conn, path+1, dir);
	if (path[0]!='/') {
		char slash[1024];
		if (AfcJoinSlash(slash, countof(slash), "", path) && SafeAfcDirOpen(conn, slash, dir))
			return TRUE;
	}
	return FALSE;
}

static void DetectAppRoot(ApplePhone* p)
{
	p->appRoot[0]=0;
	if (!p->appAfc || p->appDocsOnly)
		return;
	if (PathLooksLikeDir(p->appAfc, "Documents"))
		strcpy_s(p->appRoot, "Documents");
}

static BOOL CreateHouseArrestConn(ApplePhone* p, const char* bundle, afc_connection* out)
{
	*out=NULL;
	if (!pAMDeviceCreateHouseArrestService || !p || !p->dev || !bundle || !bundle[0])
		return FALSE;
	CFStringRef bid=CfStr(bundle);
	if (!bid)
		return FALSE;
	afc_connection conn=NULL;
	mach_error_t err=-1;
	__try {
		err=pAMDeviceCreateHouseArrestService(p->dev, bid, NULL, &conn);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		err=-1;
		conn=NULL;
	}
	pCFRelease(bid);
	if (err==0 && conn) {
		*out=conn;
		return TRUE;
	}
	if (conn && pAFCConnectionClose) {
		__try { pAFCConnectionClose(conn); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	return FALSE;
}

static BOOL StartHouseArrestSockAfc(ApplePhone* p, const char* bundle, afc_connection* outConn, int* outSock)
{
	*outConn=NULL;
	*outSock=0;
	if (!pAMDeviceStartHouseArrestService || !p || !p->dev || !bundle || !bundle[0])
		return FALSE;
	CFStringRef bid=CfStr(bundle);
	if (!bid)
		return FALSE;
	int sock=0;
	mach_error_t err=-1;
	__try {
		err=pAMDeviceStartHouseArrestService(p->dev, bid, NULL, &sock, NULL);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		err=-1;
		sock=0;
	}
	pCFRelease(bid);
	if (err!=0 || sock==0)
		return FALSE;
	afc_connection conn=NULL;
	if (!AfcOpenAny((void*)(intptr_t)sock, &conn) || !conn) {
		CloseAppleSock(&sock);
		return FALSE;
	}
	*outConn=conn;
	*outSock=sock;
	return TRUE;
}

static BOOL AfcProbe(afc_connection conn)
{
	if (!conn)
		return FALSE;
	return AfcHasDir(conn, ".") || AfcHasDir(conn, "Documents");
}

static BOOL TakeProbedAfc(afc_connection conn, afc_connection* out)
{
	if (!conn)
		return FALSE;
	if (AfcProbe(conn)) {
		*out=conn;
		return TRUE;
	}
	if (pAFCConnectionClose) {
		__try { pAFCConnectionClose(conn); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	return FALSE;
}

static void AfcConnDiscard(afc_connection conn, int* sock)
{
	if (conn && pAFCConnectionClose) {
		__try { pAFCConnectionClose(conn); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		/* AFCConnectionClose already owns the socket. closesocket here
		   closes whatever handle Windows reused next. */
		if (sock)
			*sock=0;
		return;
	}
	if (sock)
		CloseAppleSock(sock);
}

/* AFCDirectoryRead in MobileDevice.dll 1.1540 returns CFDataGetBytePtr of a
   buffer owned by the directory object. The next read reuses it, and
   AFCDirectoryClose CFReleases it. _strdup is required. free(name) is not:
   the pointer is not a malloc block. libimobiledevice's contract differs. */
static int ReadAfcNames(afc_connection conn, const char* path, char*** outNames)
{
	if (outNames)
		*outNames=NULL;
	afc_directory dir=NULL;
	if (!conn || !path || !path[0] || !pAFCDirectoryRead)
		return -1;
	AfcIoLock();
	if (!OpenAfcDir(conn, path, &dir) || !dir) {
		AfcIoUnlock();
		return -1;
	}
	int cap=32;
	int n=0;
	char** names=(char**)calloc((size_t)cap, sizeof(char*));
	if (!names) {
		if (pAFCDirectoryClose) {
			__try { pAFCDirectoryClose(conn, dir); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		}
		AfcIoUnlock();
		return -1;
	}
	for (;;) {
		char* name=NULL;
		BOOL got=FALSE;
		__try {
			got=(pAFCDirectoryRead(conn, dir, &name)==0 && name && name[0]);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			got=FALSE;
			name=NULL;
		}
		if (!got)
			break;
		if (!strcmp(name, ".") || !strcmp(name, ".."))
			continue;
		if (n>=16384)
			break;
		if (n>=cap) {
			int ncap=cap*2;
			if (ncap>16384)
				ncap=16384;
			void* grow=realloc(names, (size_t)ncap*sizeof(char*));
			if (!grow)
				break;
			names=(char**)grow;
			cap=ncap;
		}
		names[n]=_strdup(name);
		if (!names[n])
			break;
		n++;
	}
	if (pAFCDirectoryClose) {
		__try { pAFCDirectoryClose(conn, dir); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if (outNames)
		*outNames=names;
	else {
		for (int i=0;i<n;i++)
			free(names[i]);
		free(names);
	}
	AfcIoUnlock();
	return n;
}

static void FreeAfcNames(char** names, int n)
{
	if (!names)
		return;
	for (int i=0;i<n;i++)
		free(names[i]);
	free(names);
}

static BOOL OpenAfcFromHouse(void* service, int sock, afc_connection* out)
{
	*out=NULL;
	if (service && AfcOpenAny(service, out) && *out) {
		int n=ReadAfcNames(*out, ".", NULL);
		if (n>=0)
			return TRUE;
		AfcConnDiscard(*out, NULL);
		*out=NULL;
	}
	if (sock && AfcOpenAny((void*)(intptr_t)sock, out) && *out)
		return TRUE;
	return FALSE;
}

struct AfcBest {
	afc_connection conn;
	int sock;
	int score;
	BOOL docsOnly;
	char root[40];
	char how[32];
};

static void ConsiderAfc(AfcBest* best, afc_connection conn, int sock, const char* how, const char* bundle)
{
	int nRoot=ReadAfcNames(conn, ".", NULL);
	int nDocs=ReadAfcNames(conn, "Documents", NULL);
	int score=nRoot;
	BOOL docsOnly=TRUE;
	const char* root="";
	if (nDocs>score) {
		score=nDocs;
		docsOnly=FALSE;
		root="Documents";
	}
	char line[192];
	_snprintf_s(line, countof(line), _TRUNCATE, "afc %s %s root=%d docs=%d",
		how ? how : "?", bundle ? bundle : "?", nRoot, nDocs);
	MdTrace(line);
	if (score<0 || (best->how[0] && score<=best->score)) {
		AfcConnDiscard(conn, &sock);
		return;
	}
	if (best->conn)
		AfcConnDiscard(best->conn, &best->sock);
	best->conn=conn;
	best->sock=sock;
	best->score=score;
	best->docsOnly=docsOnly;
	AfcCopyStr(best->root, countof(best->root), root);
	AfcCopyStr(best->how, countof(best->how), how ? how : "");
}

static BOOL SvcSendAll(void* svc, const void* data, int n)
{
	const char* p=(const char*)data;
	while (n>0) {
		int r=-1;
		__try { r=pAMDServiceConnectionSend(svc, p, (size_t)n); }
		__except(EXCEPTION_EXECUTE_HANDLER) { r=-1; }
		if (r<=0)
			return FALSE;
		if (r>n)
			return FALSE;
		p+=r;
		n-=r;
	}
	return TRUE;
}

static BOOL SvcRecvAll(void* svc, void* data, int n)
{
	char* p=(char*)data;
	while (n>0) {
		int r=-1;
		__try { r=pAMDServiceConnectionReceive(svc, p, (size_t)n); }
		__except(EXCEPTION_EXECUTE_HANDLER) { r=-1; }
		if (r<=0)
			return FALSE;
		if (r>n)
			return FALSE;
		p+=r;
		n-=r;
	}
	return TRUE;
}

static void SvcInvalidate(void* svc)
{
	if (svc && pAMDServiceConnectionInvalidate) {
		__try { pAMDServiceConnectionInvalidate(svc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
}

static CFTypeRef SvcRecvPlist(void* svc)
{
	unsigned int be=0;
	if (!SvcRecvAll(svc, &be, 4))
		return NULL;
	unsigned int n=ntohl(be);
	if (n==0 || n>1024*1024)
		return NULL;
	char* buf=(char*)malloc((size_t)n+1);
	if (!buf)
		return NULL;
	if (!SvcRecvAll(svc, buf, (int)n)) {
		free(buf);
		return NULL;
	}
	buf[n]=0;
	CFTypeRef pl=NULL;
	if (pCFDataCreate && pCFPropertyListCreateWithData) {
		CFDataRef d=pCFDataCreate(NULL, (const unsigned char*)buf, (CFIndex)n);
		if (d) {
			pl=pCFPropertyListCreateWithData(NULL, d, 0, NULL, NULL);
			pCFRelease(d);
		}
	}
	free(buf);
	return pl;
}

static BOOL SvcVendCommand(void* svc, const char* command, const char* bundle)
{
	char xml[1024];
	if (_snprintf_s(xml, countof(xml), _TRUNCATE,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
		"<plist version=\"1.0\"><dict>"
		"<key>Command</key><string>%s</string>"
		"<key>Identifier</key><string>%s</string>"
		"</dict></plist>", command, bundle)<0)
		return FALSE;
	unsigned int be=htonl((unsigned int)strlen(xml));
	if (!SvcSendAll(svc, &be, 4) || !SvcSendAll(svc, xml, (int)strlen(xml))) {
		MdTrace("secure send fail");
		return FALSE;
	}
	CFTypeRef pl=SvcRecvPlist(svc);
	WCHAR err[80], status[80];
	err[0]=0;
	status[0]=0;
	if (pl) {
		DictStr(pl, "Error", err, 80);
		DictStr(pl, "Status", status, 80);
		pCFRelease(pl);
	}
	char note[220];
	_snprintf_s(note, countof(note), _TRUNCATE, "secure %s %s err=%ls status=%ls",
		command, bundle, err, status);
	MdTrace(note);
	return err[0]==0 && (
		_wcsicmp(status, L"Complete")==0 ||
		_wcsicmp(status, L"Success")==0 ||
		_wcsicmp(status, L"Ready")==0);
}

static BOOL SecureVendAfc(ApplePhone* p, const char* bundle, const char* command, afc_connection* outAfc, void** outSvc)
{
	*outAfc=NULL;
	*outSvc=NULL;
	if (!p || !pAMDeviceSecureStartService || !pAMDServiceConnectionSend || !pAMDServiceConnectionReceive || !pAFCConnectionOpen)
		return FALSE;
	CFStringRef name=CfStr("com.apple.mobile.house_arrest");
	if (!name)
		return FALSE;
	void* svc=NULL;
	mach_error_t err=-1;
	__try { err=pAMDeviceSecureStartService(p->dev, name, NULL, &svc); }
	__except(EXCEPTION_EXECUTE_HANDLER) { err=-1; svc=NULL; }
	pCFRelease(name);
	char line[160];
	_snprintf_s(line, countof(line), _TRUNCATE, "secure start %s err=%d", command, (int)err);
	MdTrace(line);
	if (err!=0 || !svc)
		return FALSE;
	if (!SvcVendCommand(svc, command, bundle)) {
		SvcInvalidate(svc);
		return FALSE;
	}
	afc_connection afc=NULL;
	int openErr=-1;
	__try { openErr=pAFCConnectionOpen(svc, 0, &afc); }
	__except(EXCEPTION_EXECUTE_HANDLER) { openErr=-1; afc=NULL; }
	if (openErr!=0 || !afc) {
		int s=pAMDServiceConnectionGetSocket ? pAMDServiceConnectionGetSocket(svc) : 0;
		afc=NULL;
		if (s) {
			__try { openErr=pAFCConnectionOpen((void*)(intptr_t)s, 0, &afc); }
			__except(EXCEPTION_EXECUTE_HANDLER) { openErr=-1; afc=NULL; }
		}
		_snprintf_s(line, countof(line), _TRUNCATE, "afc open sock=%d err=%d", s, openErr);
	} else {
		_snprintf_s(line, countof(line), _TRUNCATE, "afc open svc err=%d", openErr);
	}
	MdTrace(line);
	if (!afc) {
		SvcInvalidate(svc);
		return FALSE;
	}
	void* ssl=NULL;
	if (pAMDServiceConnectionGetSecureIOContext) {
		__try { ssl=pAMDServiceConnectionGetSecureIOContext(svc); }
		__except(EXCEPTION_EXECUTE_HANDLER) { ssl=NULL; }
	}
	if (ssl && pAFCConnectionSetSecureContext) {
		__try { pAFCConnectionSetSecureContext(afc, ssl); }
		__except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	*outAfc=afc;
	*outSvc=svc;
	return TRUE;
}

static BOOL UseSecureAfc(ApplePhone* p, const char* bundle, const char* command, afc_connection* outConn, int* outSock, BOOL* docsOnly, char* rootOut, int rootCch)
{
	afc_connection conn=NULL;
	void* svc=NULL;
	if (!SecureVendAfc(p, bundle, command, &conn, &svc))
		return FALSE;
	AfcBest best;
	memset(&best, 0, sizeof(best));
	best.score=-1;
	ConsiderAfc(&best, conn, 0, command, bundle);
	if (!best.conn || best.score<=0) {
		if (best.conn)
			AfcConnDiscard(best.conn, &best.sock);
		SvcInvalidate(svc);
		return FALSE;
	}
	p->appSvc=svc;
	*outConn=best.conn;
	*outSock=0;
	if (docsOnly)
		*docsOnly=best.docsOnly;
	if (rootOut && rootCch>0)
		AfcCopyStr(rootOut, (size_t)rootCch, best.root);
	char line[192];
	_snprintf_s(line, countof(line), _TRUNCATE, "afc use %s %s score=%d root=%s docsOnly=%d",
		command, bundle, best.score, best.root, best.docsOnly ? 1 : 0);
	MdLogAt(1, line);
	return TRUE;
}

static BOOL VendHouseArrestAfc(ApplePhone* p, const char* bundle, const char* command, afc_connection* outConn, int* outSock)
{
	*outConn=NULL;
	*outSock=0;
	int sock=0;
	void* service=NULL;
	if (!HouseArrest(p, bundle, command, &sock, &service) || !sock)
		return FALSE;
	afc_connection conn=NULL;
	if (!OpenAfcFromHouse(service, sock, &conn) || !conn) {
		CloseAppleSock(&sock);
		return FALSE;
	}
	*outConn=conn;
	*outSock=sock;
	return TRUE;
}

static BOOL AppDocumentsOpen(ApplePhone* p, const char* bundle, afc_connection* outConn, int* outSock, BOOL* docsOnly, char* rootOut, int rootCch, BOOL skipDocuments)
{
	*outConn=NULL;
	*outSock=0;
	if (docsOnly)
		*docsOnly=FALSE;
	if (rootOut && rootCch>0)
		rootOut[0]=0;
	if (!p || !bundle || !bundle[0] || !EnsureLockdown(p))
		return FALSE;
	UNREFERENCED_PARAMETER(skipDocuments);

	/* The house_arrest socket from SecureStart is TLS. Raw send/recv never
	   gets a reply; AMDServiceConnectionSend does. */
	if (UseSecureAfc(p, bundle, "VendDocuments", outConn, outSock, docsOnly, rootOut, rootCch))
		return TRUE;
	if (UseSecureAfc(p, bundle, "VendContainer", outConn, outSock, docsOnly, rootOut, rootCch))
		return TRUE;

	AfcBest best;
	memset(&best, 0, sizeof(best));
	best.score=-1;
	char fallback[32];
	char fallbackRoot[40];
	fallback[0]=0;
	fallbackRoot[0]=0;
	int fallbackScore=-1;
	BOOL fallbackDocs=FALSE;

	/* Create/Start speak AFC directly. Raw VendDocuments on this phone
	   gets no reply and was stalling every folder for many seconds. */
	afc_connection conn=NULL;
	if (CreateHouseArrestConn(p, bundle, &conn) && conn) {
		ConsiderAfc(&best, conn, 0, "Create", bundle);
	} else {
		MdTrace("afc Create open fail");
	}
	if (!(best.score>0 && best.conn)) {
		if (best.score>=0 && best.how[0]) {
			AfcCopyStr(fallback, countof(fallback), best.how);
			AfcCopyStr(fallbackRoot, countof(fallbackRoot), best.root);
			fallbackScore=best.score;
			fallbackDocs=best.docsOnly;
		}
		if (best.conn) {
			AfcConnDiscard(best.conn, &best.sock);
			best.conn=NULL;
		}
		int sock=0;
		conn=NULL;
		if (StartHouseArrestSockAfc(p, bundle, &conn, &sock) && conn)
			ConsiderAfc(&best, conn, sock, "Start", bundle);
		else
			MdTrace("afc Start open fail");
		if (!(best.score>0 && best.conn)) {
			if (best.score>fallbackScore && best.how[0]) {
				AfcCopyStr(fallback, countof(fallback), best.how);
				AfcCopyStr(fallbackRoot, countof(fallbackRoot), best.root);
				fallbackScore=best.score;
				fallbackDocs=best.docsOnly;
			}
			if (best.conn) {
				AfcConnDiscard(best.conn, &best.sock);
				best.conn=NULL;
			}
			if (fallbackScore<0) {
				sock=0;
				conn=NULL;
				if (VendHouseArrestAfc(p, bundle, "VendDocuments", &conn, &sock))
					ConsiderAfc(&best, conn, sock, "VendDocuments", bundle);
			} else {
				conn=NULL;
				int sock2=0;
				BOOL reopened=FALSE;
				if (!strcmp(fallback, "Create"))
					reopened=CreateHouseArrestConn(p, bundle, &conn);
				else if (!strcmp(fallback, "Start"))
					reopened=StartHouseArrestSockAfc(p, bundle, &conn, &sock2);
				if (reopened && conn) {
					best.conn=conn;
					best.sock=sock2;
					best.score=fallbackScore;
					best.docsOnly=fallbackDocs;
					AfcCopyStr(best.root, countof(best.root), fallbackRoot);
					AfcCopyStr(best.how, countof(best.how), fallback);
				}
			}
		}
	}
	if (!best.conn) {
		MdLog("afc none");
		return FALSE;
	}
	char line[192];
	_snprintf_s(line, countof(line), _TRUNCATE, "afc use %s %s score=%d root=%s docsOnly=%d",
		best.how, bundle, best.score, best.root, best.docsOnly ? 1 : 0);
	MdLogAt(1, line);
	*outConn=best.conn;
	*outSock=best.sock;
	if (docsOnly)
		*docsOnly=best.docsOnly;
	if (rootOut && rootCch>0)
		AfcCopyStr(rootOut, (size_t)rootCch, best.root);
	return TRUE;
}

static BOOL EnsureAppAfc(ApplePhone* p, LPCWSTR appName, BOOL preferDocuments, BOOL skipDocuments)
{
	if (!p)
		return FALSE;
	if (p->napps==0)
		RefreshApps(p);
	AppleApp* a=FindAppByName(p, appName);
	if (!a)
		return FALSE;
	if (p->appMiss[0] && _stricmp(p->appMiss, a->bundle)==0 &&
		GetTickCount()-p->appMissTick<2000)
		return FALSE;
	if (p->appAfc && _stricmp(p->appBundle, a->bundle)==0)
		return TRUE;
	if (p->appXfer)
		return FALSE;
	CloseAppAfc(p);
	UNREFERENCED_PARAMETER(preferDocuments);
	UNREFERENCED_PARAMETER(skipDocuments);
	afc_connection conn=NULL;
	int sock=0;
	BOOL docsOnly=FALSE;
	char root[40];
	root[0]=0;
	if (!AppDocumentsOpen(p, a->bundle, &conn, &sock, &docsOnly, root, (int)sizeof(root), skipDocuments)) {
		p->lastHouseArrestErr=1;
		SetPhoneLastError(p, L"Документы приложений", L"App Documents", 0xE8000001, L"house_arrest не открылся.", L"house_arrest service failed to open.");
		AfcCopyStr(p->appMiss, countof(p->appMiss), a->bundle);
		p->appMissTick=GetTickCount();
		return FALSE;
	}
	p->lastHouseArrestErr=0;
	p->appMiss[0]=0;
	p->appAfc=conn;
	p->appSock=sock;
	p->appDocsOnly=docsOnly;
	strcpy_s(p->appBundle, a->bundle);
	AfcCopyStr(p->appRoot, countof(p->appRoot), root);
	return TRUE;
}

static void SockRecvTimeout(void* svc, DWORD ms)
{
	if (!svc || !pAMDServiceConnectionGetSocket)
		return;
	int s=0;
	__try { s=pAMDServiceConnectionGetSocket(svc); }
	__except(EXCEPTION_EXECUTE_HANDLER) { s=0; }
	if (!s)
		return;
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, sizeof(ms));
}

static void* StartSecureSvc(ApplePhone* p, const char* serviceName)
{
	if (!p || !p->dev || !serviceName || !pAMDeviceSecureStartService)
		return NULL;
	CFStringRef name=CfStr(serviceName);
	if (!name)
		return NULL;
	void* svc=NULL;
	mach_error_t err=-1;
	__try { err=pAMDeviceSecureStartService(p->dev, name, NULL, &svc); }
	__except(EXCEPTION_EXECUTE_HANDLER) { err=-1; svc=NULL; }
	pCFRelease(name);
	char line[160];
	_snprintf_s(line, countof(line), _TRUNCATE, "secure start %s err=%d", serviceName, (int)err);
	MdTrace(line);
	if (err!=0 || !svc)
		return NULL;
	return svc;
}

/* crashreportmover copies pending logs into the AFC directory, then sends "ping". */
static void FlushCrashMover(ApplePhone* p)
{
	void* svc=StartSecureSvc(p, "com.apple.crashreportmover");
	if (!svc) {
		MdTrace("panic mover none");
		return;
	}
	SockRecvTimeout(svc, 8000);
	char buf[8];
	memset(buf, 0, sizeof(buf));
	int got=0;
	while (got<5) {
		int r=-1;
		__try { r=pAMDServiceConnectionReceive(svc, buf+got, (size_t)(5-got)); }
		__except(EXCEPTION_EXECUTE_HANDLER) { r=-1; }
		if (r<=0 || r>5-got)
			break;
		got+=r;
	}
	char line[96];
	_snprintf_s(line, countof(line), _TRUNCATE, "panic mover n=%d %02x %02x %02x %02x %02x",
		got,
		(unsigned char)buf[0], (unsigned char)buf[1], (unsigned char)buf[2],
		(unsigned char)buf[3], (unsigned char)buf[4]);
	MdTrace(line);
	SvcInvalidate(svc);
}

static BOOL OpenPanicSecure(ApplePhone* p, afc_connection* outAfc, void** outSvc)
{
	*outAfc=NULL;
	*outSvc=NULL;
	void* svc=StartSecureSvc(p, "com.apple.crashreportcopymobile");
	if (!svc)
		return FALSE;
	afc_connection afc=NULL;
	int openErr=-1;
	__try { openErr=pAFCConnectionOpen(svc, 0, &afc); }
	__except(EXCEPTION_EXECUTE_HANDLER) { openErr=-1; afc=NULL; }
	if (openErr!=0 || !afc) {
		int s=0;
		if (pAMDServiceConnectionGetSocket) {
			__try { s=pAMDServiceConnectionGetSocket(svc); }
			__except(EXCEPTION_EXECUTE_HANDLER) { s=0; }
		}
		afc=NULL;
		if (s) {
			__try { openErr=pAFCConnectionOpen((void*)(intptr_t)s, 0, &afc); }
			__except(EXCEPTION_EXECUTE_HANDLER) { openErr=-1; afc=NULL; }
		}
	}
	char line[80];
	_snprintf_s(line, countof(line), _TRUNCATE, "panic afc open err=%d", openErr);
	MdTrace(line);
	if (!afc) {
		SvcInvalidate(svc);
		return FALSE;
	}
	void* ssl=NULL;
	if (pAMDServiceConnectionGetSecureIOContext) {
		__try { ssl=pAMDServiceConnectionGetSecureIOContext(svc); }
		__except(EXCEPTION_EXECUTE_HANDLER) { ssl=NULL; }
	}
	if (ssl && pAFCConnectionSetSecureContext) {
		int se=-1;
		__try { se=pAFCConnectionSetSecureContext(afc, ssl); }
		__except(EXCEPTION_EXECUTE_HANDLER) { se=-1; }
		_snprintf_s(line, countof(line), _TRUNCATE, "panic ssl %d", se);
		MdTrace(line);
	} else
		MdTrace("panic ssl none");
	*outAfc=afc;
	*outSvc=svc;
	return TRUE;
}

static int CopyPanicDir(afc_connection conn, const char* path, WIN32_FIND_DATAW** out)
{
	*out=NULL;
	char** names=NULL;
	int n=ReadAfcNames(conn, path, &names);
	char line[128];
	_snprintf_s(line, countof(line), _TRUNCATE, "panic dir %s n=%d", path ? path : "?", n);
	MdLogAt(n>0 ? 1 : 2, line);
	if (n<=0) {
		FreeAfcNames(names, 0);
		return n;
	}
	int cap=n;
	if (cap>APPLE_PANIC_MAX)
		cap=APPLE_PANIC_MAX;
	WIN32_FIND_DATAW* dst=(WIN32_FIND_DATAW*)calloc((size_t)cap, sizeof(WIN32_FIND_DATAW));
	if (!dst) {
		FreeAfcNames(names, n);
		return -1;
	}
	const char* statDir=(path && path[0] && strcmp(path, "/")!=0 && strcmp(path, ".")!=0) ? path : ".";
	int kept=0;
	if (n>cap) {
		for (int i=0; i<n && kept<cap; i++) {
			WIN32_FIND_DATAW fd;
			if (!names[i] || !names[i][0])
				continue;
			FillFindFromAfc(conn, statDir, names[i], &fd);
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				dst[kept++]=fd;
		}
		for (int i=0; i<n && kept<cap; i++) {
			WIN32_FIND_DATAW fd;
			if (!names[i] || !names[i][0])
				continue;
			FillFindFromAfc(conn, statDir, names[i], &fd);
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				dst[kept++]=fd;
		}
		MdLog("panic list truncated");
	} else {
		for (int i=0; i<n; i++) {
			if (!names[i] || !names[i][0])
				continue;
			FillFindFromAfc(conn, statDir, names[i], &dst[kept]);
			kept++;
		}
	}
	FreeAfcNames(names, n);
	if (kept<=0) {
		free(dst);
		return 0;
	}
	*out=dst;
	return kept;
}

struct PanicOpenJob {
	int phone;
	WCHAR udid[80];
	WCHAR name[128];
	HANDLE done;
	volatile LONG cancel;
	volatile LONG detached;
	BOOL ok;
};

/* crashreportcopymobile often never answers. The open stays on a worker.
   The panel waits at most a couple of seconds, with a progress callback,
   then shows a placeholder until the worker stores the listing. */
#define APPLE_PANIC_FAIL_MS 4000
#define APPLE_PANIC_UI_WAIT_MS 2000

static void PanicDiscard(afc_connection conn, void* svc)
{
	if (conn && pAFCConnectionClose) {
		__try { pAFCConnectionClose(conn); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if (svc)
		SvcInvalidate(svc);
}

static ApplePhone* PanicJobPhone(const PanicOpenJob* j)
{
	if (!j || j->phone<0 || j->phone>=g_nphones)
		return NULL;
	ApplePhone* p=&g_phones[j->phone];
	if (j->udid[0]) {
		if (_wcsicmp(p->udid, j->udid)!=0)
			return NULL;
	} else if (!j->name[0] || _wcsicmp(p->name, j->name)!=0)
		return NULL;
	return p;
}

static void PanicStore(PanicOpenJob* j, afc_connection conn, void* svc, WIN32_FIND_DATAW* ents, int nent)
{
	AppleLock();
	ApplePhone* p=PanicJobPhone(j);
	if (!p || p->xferGone) {
		BOOL sweep=p && p->xferGone;
		if (p) {
			DWORD now=GetTickCount();
			if (!p->panicFailTick)
				p->panicFailTick=now ? now : 1;
			InterlockedExchange(&p->panicBusy, 0);
		}
		AppleUnlock();
		PanicDiscard(conn, svc);
		free(ents);
		if (sweep) {
			AppleLock();
			SweepGonePhones();
			AppleUnlock();
		}
		return;
	}
	if (p->panicAfc && p->panicAfc!=conn && pAFCConnectionClose) {
		__try { pAFCConnectionClose(p->panicAfc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if (p->panicSvc && p->panicSvc!=svc && pAMDServiceConnectionInvalidate) {
		__try { pAMDServiceConnectionInvalidate(p->panicSvc); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	free(p->panicEnt);
	p->panicEnt=NULL;
	p->panicAfc=conn;
	p->panicSvc=svc;
	p->panicSock=0;
	p->nPanicEnt=0;
	p->panicListed=conn!=NULL;
	if (conn && nent>0 && ents) {
		p->panicEnt=ents;
		p->nPanicEnt=nent;
		p->panicFailTick=0;
	} else {
		DWORD now=GetTickCount();
		p->panicFailTick=now ? now : 1;
		if (!(conn && nent>0))
			free(ents);
	}
	InterlockedExchange(&p->panicBusy, 0);
	AppleUnlock();
}

static DWORD WINAPI PanicOpenThread(LPVOID arg)
{
	PanicOpenJob* j=(PanicOpenJob*)arg;
	afc_connection conn=NULL;
	void* svc=NULL;
	WIN32_FIND_DATAW* ents=NULL;
	int nent=0;
	BOOL ok=FALSE;
	AppleLock();
	ApplePhone* p=PanicJobPhone(j);
	BOOL run=p && !p->xferGone && !j->cancel;
	AppleUnlock();
	if (run) {
		FlushCrashMover(p);
		if (!j->cancel && OpenPanicSecure(p, &conn, &svc))
			ok=TRUE;
		if (!ok && !j->cancel) {
			int sock=0;
			if (StartNamedService(p, "com.apple.crashreportcopymobile", &sock) && sock) {
				if (AfcOpenAny((void*)(intptr_t)(unsigned)sock, &conn))
					ok=TRUE;
				else
					CloseAppleSock(&sock);
			}
		}
	}
	if (ok && conn && !j->cancel) {
		nent=CopyPanicDir(conn, "/", &ents);
		if (nent<0) {
			free(ents);
			ents=NULL;
			nent=CopyPanicDir(conn, ".", &ents);
		}
		if (nent<=0) {
			free(ents);
			ents=NULL;
			nent=CopyPanicDir(conn, "Panics", &ents);
		}
		if (nent<0)
			nent=0;
	}
	if (!ok && !j->cancel) {
		MdLog("panic open fail");
		AppleLock();
		ApplePhone* p2=PanicJobPhone(j);
		if (p2) {
			p2->lastPanicErr=1;
			SetPhoneLastError(p2, L"Журналы (Logs)", L"Logs (Crash reports)", 0xE8000001, L"crashreport не запустился.", L"crashreport service failed to start.");
		}
		AppleUnlock();
	}
	if (ok && !j->cancel) {
		AppleLock();
		ApplePhone* p2=PanicJobPhone(j);
		if (p2)
			p2->lastPanicErr=0;
		AppleUnlock();
	}
	if (j->cancel || !ok) {
		PanicDiscard(conn, svc);
		free(ents);
		conn=NULL;
		svc=NULL;
		ents=NULL;
		nent=0;
		ok=FALSE;
	}
	PanicStore(j, conn, svc, ents, nent);
	j->ok=ok && conn!=NULL;
	/* done is this thread's duplicate. Close it only after SetEvent returns. */
	HANDLE done=j->done;
	j->done=NULL;
	if (done) {
		SetEvent(done);
		CloseHandle(done);
	}
	if (InterlockedCompareExchange(&j->detached, 0, 0))
		free(j);
	return 0;
}

static BOOL PanicReady(const ApplePhone* p)
{
	return p && ((p->panicXfer && p->panicAfc) || (p->panicAfc && p->nPanicEnt>0 && p->panicEnt));
}

static BOOL PanicFailCooling(const ApplePhone* p)
{
	return p && p->panicFailTick && (GetTickCount()-p->panicFailTick)<APPLE_PANIC_FAIL_MS;
}

static const WCHAR* PanicWaitName(void)
{
	return GetPluginUiLanguage()==1 ? L"Чтение журналов…" : L"Reading logs…";
}

static BOOL IsPanicWaitName(LPCWSTR name)
{
	if (!name || !name[0])
		return FALSE;
	return _wcsicmp(name, L"Чтение журналов…")==0 || _wcsicmp(name, L"Reading logs…")==0;
}

static BOOL PathHasPanicWait(LPCWSTR rel)
{
	if (!rel)
		return FALSE;
	WCHAR buf[1024];
	wcslcpy(buf, rel, 1024);
	for (WCHAR* s=buf; *s; ) {
		WCHAR* sl=wcschr(s, '\\');
		if (sl)
			*sl=0;
		if (IsPanicWaitName(s))
			return TRUE;
		if (!sl)
			break;
		s=sl+1;
	}
	return FALSE;
}

static void FillPanicWaitFd(WIN32_FIND_DATAW* fd)
{
	memset(fd, 0, sizeof(*fd));
	wcslcpy(fd->cFileName, PanicWaitName(), MAX_PATH);
	fd->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
	fd->ftLastWriteTime.dwHighDateTime=FT_NO_TIME_HIGH;
	fd->ftLastWriteTime.dwLowDateTime=FT_NO_TIME_LOW;
}

/* Caller is the TC thread. Escape stops the wait; the worker keeps going. */
static void PanicWaitUi(ApplePhone* p, DWORD ms)
{
	if (!p)
		return;
	DWORD t0=GetTickCount();
	int pct=0;
	WCHAR path[300];
	WCHAR msg[80];
	swprintf_s(path, countof(path), L"\\%s\\%s", p->name, APPLE_PANICS);
	wcslcpy(msg, PanicWaitName(), 80);
	while (p->panicBusy && (GetTickCount()-t0)<ms) {
		if (ProgressProcT(PluginNumber, path, msg, pct))
			return;
		pct+=15;
		if (pct>90)
			pct=90;
		DWORD elapsed=GetTickCount()-t0;
		if (elapsed>=ms)
			break;
		DWORD slice=ms-elapsed;
		if (slice>200)
			slice=200;
		Sleep(slice);
	}
}

/* Starts the worker and returns. Does not wait for MobileDevice. */
static BOOL EnsurePanicAfc(ApplePhone* p)
{
	if (!p)
		return FALSE;
	if (PanicReady(p) || p->panicBusy || PanicFailCooling(p))
		return PanicReady(p);
	if (!EnsureLockdown(p) || !pAFCConnectionOpen)
		return FALSE;
	AppleLock();
	int phone=(int)(p-g_phones);
	BOOL slot=phone>=0 && phone<g_nphones && &g_phones[phone]==p;
	BOOL skip=!slot || p->panicBusy || PanicReady(p) || PanicFailCooling(p);
	BOOL ready=PanicReady(p);
	AppleUnlock();
	if (skip)
		return ready;
	if (p->panicAfc || p->panicSvc || p->panicEnt)
		ClosePanicAfc(p);
	PanicOpenJob* j=(PanicOpenJob*)calloc(1, sizeof(*j));
	if (!j)
		return FALSE;
	j->phone=phone;
	InterlockedExchange(&j->detached, 1);
	AppleLock();
	if (&g_phones[phone]!=p || p->panicBusy || PanicReady(p) || PanicFailCooling(p)) {
		ready=PanicReady(p);
		AppleUnlock();
		free(j);
		return ready;
	}
	wcslcpy(j->udid, p->udid, 80);
	wcslcpy(j->name, p->name, 128);
	InterlockedExchange(&p->panicBusy, 1);
	AppleUnlock();
	HANDLE th=CreateThread(NULL, 0, PanicOpenThread, j, 0, NULL);
	if (!th) {
		InterlockedExchange(&p->panicBusy, 0);
		free(j);
		return FALSE;
	}
	/* The worker frees j. Do not touch it after CreateThread. */
	CloseHandle(th);
	return FALSE;
}

static void JoinAfc(const char* prefix, const char* rel, char* out, int cch)
{
	if (!out || cch<=0)
		return;
	if (rel && AfcPathHasDotDot(rel)) {
		out[0]=0;
		return;
	}
	if (!rel || !rel[0] || !strcmp(rel, "/") || !strcmp(rel, ".")) {
		if (prefix && prefix[0])
			AfcCopyStr(out, (size_t)cch, prefix);
		else
			out[0]=0;
		return;
	}
	if (prefix && prefix[0]) {
		if (prefix[0]=='/' && prefix[1]==0)
			AfcJoinSlash(out, (size_t)cch, "", rel);
		else
			AfcJoinSlash(out, (size_t)cch, prefix, rel);
	} else
		AfcCopyStr(out, (size_t)cch, rel);
}

static void AppAfcPath(const char* root, const char* rel, char* out, int cch)
{
	if (!out || cch<=0)
		return;
	out[0]=0;
	if (rel && AfcPathHasDotDot(rel))
		return;
	while (rel && *rel=='/')
		rel++;
	if (!rel || !rel[0] || !strcmp(rel, ".")) {
		if (root && root[0])
			AfcCopyStr(out, (size_t)cch, root);
		else
			AfcCopyStr(out, (size_t)cch, ".");
		return;
	}
	if (root && root[0] && _stricmp(rel, "Documents")!=0 && _strnicmp(rel, "Documents/", 10)!=0)
		AfcJoinSlash(out, (size_t)cch, root, rel);
	else
		AfcCopyStr(out, (size_t)cch, rel);
}

static BOOL ResolveAfc(ApplePhone* p, LPCWSTR rel, afc_connection* conn, char* path, int pathcch, BOOL forWrite)
{
	WCHAR app[128];
	char relAfc[1024];
	int kind=ParseAppleRel(rel, app, 128, relAfc, 1024);
	if (kind<=AR_ROOT || kind==AR_APPS)
		return FALSE;
	if (relAfc[0] && AfcPathHasDotDot(relAfc))
		return FALSE;
	if (kind==AR_DCIM_RAW) {
		if (!EnsureSession(p) || !p->afc)
			return FALSE;
		*conn=p->afc;
		if (!relAfc || !relAfc[0])
			return AfcCopyStr(path, (size_t)pathcch, "DCIM");
		return AfcCopyStr(path, (size_t)pathcch, relAfc);
	}
	if (kind==AR_PHOTOS || kind==AR_PHOTOS_REL) {
		if (!EnsureSession(p) || !p->afc)
			return FALSE;
		*conn=p->afc;
		if (kind==AR_PHOTOS)
			return FALSE;
		WCHAR key[80];
		PhoneKey(p, key, 80);
		return ApplePhotosResolve(key, relAfc, path, pathcch);
	}
	if (kind==AR_APP || kind==AR_APP_REL) {
		if (forWrite && kind==AR_APP)
			return FALSE;
		if (!EnsureAppAfc(p, app, FALSE, FALSE) || !p->appAfc)
			return FALSE;
		*conn=p->appAfc;
		AppAfcPath(p->appRoot, relAfc, path, pathcch);
		return path[0]!=0;
	}
	if (kind==AR_PANICS || kind==AR_PANICS_REL) {
		if (forWrite && kind==AR_PANICS)
			return FALSE;
		if (PathHasPanicWait(rel))
			return FALSE;
		if (!EnsurePanicAfc(p) || !p->panicAfc)
			return FALSE;
		*conn=p->panicAfc;
		if (kind==AR_PANICS)
			strcpy_s(path, pathcch, ".");
		else
			strcpy_s(path, pathcch, relAfc);
		return TRUE;
	}
	return FALSE;
}

static int PhotoStat(void* conn, const char* path, ULONGLONG* size, ULONGLONG* mtimeRaw, ULONGLONG* birthRaw)
{
	if (size) *size=0;
	if (mtimeRaw) *mtimeRaw=0;
	if (birthRaw) *birthRaw=0;
	if (!conn || !path || !path[0] || !pAFCFileInfoOpen)
		return -1;
	afc_dictionary dict=NULL;
	int err=-1;
	__try {
		err=pAFCFileInfoOpen((afc_connection)conn, path, &dict);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		err=-1;
		dict=NULL;
	}
	if (err!=0 || !dict)
		return 0;
	int kind=1;
	for (;;) {
		char *k=NULL, *v=NULL;
		if (!AfcDictNext(dict, &k, &v) || !k)
			break;
		if (!v)
			continue;
		if (!strcmp(k, "st_ifmt") && (strstr(v, "DIR") || strstr(v, "S_IFDIR")))
			kind=2;
		if (!strcmp(k, "st_size") && size)
			*size=_strtoui64(v, NULL, 10);
		if (!strcmp(k, "st_mtime") && mtimeRaw)
			*mtimeRaw=_strtoui64(v, NULL, 10);
		if (!strcmp(k, "st_birthtime") && birthRaw)
			*birthRaw=_strtoui64(v, NULL, 10);
	}
	AfcDictClose(dict);
	return kind;
}

static int PhotoPull(void* conn, const char* remote, const wchar_t* local)
{
	if (!conn || !remote || !remote[0] || !local || !local[0] || !pAFCFileRefRead)
		return -1;
	AfcIoLock();
	afc_file_ref ref=0;
	if (SafeAfcFileOpen((afc_connection)conn, remote, 1, &ref)!=0 || !ref) {
		AfcIoUnlock();
		return -1;
	}
	HANDLE out=CreateFileW(local, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (out==INVALID_HANDLE_VALUE) {
		SafeAfcFileClose((afc_connection)conn, ref);
		AfcIoUnlock();
		return -1;
	}
	char* buf=(char*)malloc(256*1024);
	if (!buf) {
		CloseHandle(out);
		DeleteFileW(local);
		SafeAfcFileClose((afc_connection)conn, ref);
		AfcIoUnlock();
		return -1;
	}
	int ok=0;
	for (;;) {
		size_t n=256*1024;
		int err=-1;
		__try {
			err=pAFCFileRefRead((afc_connection)conn, ref, buf, &n);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			err=-1;
		}
		if (err!=0 || n>256*1024) {
			ok=-1;
			break;
		}
		if (n==0)
			break;
		DWORD left=(DWORD)n;
		char* pbuf=buf;
		while (left) {
			DWORD wr=0;
			if (!WriteFile(out, pbuf, left, &wr, NULL) || wr==0) {
				ok=-1;
				break;
			}
			pbuf+=wr;
			left-=wr;
		}
		if (ok!=0)
			break;
	}
	free(buf);
	CloseHandle(out);
	SafeAfcFileClose((afc_connection)conn, ref);
	AfcIoUnlock();
	if (ok!=0)
		DeleteFileW(local);
	return ok;
}

static int PhotoListDir(void* conn, const char* path, char*** names)
{
	if (names)
		*names=NULL;
	if (!conn || !path)
		return -1;
	return ReadAfcNames((afc_connection)conn, path, names);
}

static void PhotosLog(const char* line)
{
	int level=2;
	if (!line)
		return;
	if (strstr(line, "fail") || strstr(line, "missing") || strstr(line, "unusable")
		|| strstr(line, "no filename") || strstr(line, "no ZASSET")
		|| strncmp(line, "photos sql ", 11)==0)
		level=0;
	else if (strncmp(line, "photos sqlite assets", 20)==0
		|| strncmp(line, "photos dcim assets", 18)==0)
		level=1;
	MdLogAt(level, line);
}

static void ApplePhotosBind(void)
{
	static int done=0;
	if (done)
		return;
	AppleAfcIo io;
	memset(&io, 0, sizeof(io));
	io.pull=PhotoPull;
	io.stat=PhotoStat;
	io.list=PhotoListDir;
	io.log=PhotosLog;
	ApplePhotosSetIo(&io);
	done=1;
}

static AppleFind* NewFind(int phone, int kind)
{
	AppleFind* f=(AppleFind*)calloc(1, sizeof(AppleFind));
	f->magic=APPLE_FIND_MAGIC;
	f->phone=phone;
	f->kind=kind;
	return f;
}

static int SnapshotAfcDir(afc_connection conn, const char* path, WIN32_FIND_DATAW** out)
{
	*out=NULL;
	if (!conn || !path || !path[0])
		return -1;
	char** names=NULL;
	int n=ReadAfcNames(conn, path, &names);
	char opened[1024];
	AfcCopyStr(opened, sizeof(opened), (strcmp(path, "/")==0 || strcmp(path, ".")==0) ? "." : path);
	if (n<=0 && strcmp(path, "Documents")==0) {
		FreeAfcNames(names, n>0 ? n : 0);
		names=NULL;
		n=ReadAfcNames(conn, ".", &names);
		AfcCopyStr(opened, sizeof(opened), ".");
	}
	if (n<=0) {
		FreeAfcNames(names, n>0 ? n : 0);
		return n;
	}
	WIN32_FIND_DATAW* ents=(WIN32_FIND_DATAW*)calloc((size_t)n, sizeof(WIN32_FIND_DATAW));
	if (!ents) {
		FreeAfcNames(names, n);
		return -1;
	}
	/* Directory is closed. Stat afterwards so FileInfo cannot cut the listing short. */
	for (int i=0;i<n;i++)
		FillFindFromAfc(conn, opened, names[i], &ents[i]);
	FreeAfcNames(names, n);
	*out=ents;
	return n;
}

BOOL AppleMdFindFirst(LPCWSTR deviceName, LPCWSTR relPath, WIN32_FIND_DATAW* fd, HANDLE* out)
{
	*out=INVALID_HANDLE_VALUE;
	AppleLock();
	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		AppleUnlock();
		return FALSE;
	}
	WCHAR app[128];
	char afcPath[1024];
	int kind=ParseAppleRel(relPath, app, 128, afcPath, 1024);
	if (kind<0) {
		AppleUnlock();
		return FALSE;
	}
	AppleFind* f=NULL;

	int phoneIdx=(int)(p-g_phones);
	WCHAR phoneKey[80];
	PhoneKey(p, phoneKey, 80);
	if (kind==AR_ROOT) {
		f=NewFind(phoneIdx, AFK_ROOT);
		f->index=1;
		FillDirFd(APPLE_PHOTOS, fd);
		*out=(HANDLE)f;
		AppleUnlock();
		return TRUE;
	}

	/* Never call Apple StartService / AFCDirectoryOpen while holding AppleLock:
	   CFRunLoop callbacks need the same lock. */
	if (kind==AR_PHOTOS || kind==AR_PHOTOS_REL)
		XferAddKind(p, 1, 1);
	AppleUnlock();

	if (kind==AR_APPS) {
		p=PhoneAfterUnlock(phoneIdx, phoneKey);
		if (!p)
			return FALSE;
		RefreshApps(p);
		AppleLock();
		p=PhoneAfterUnlock(phoneIdx, phoneKey);
		if (!p || p->napps==0) {
			AppleUnlock();
			return FALSE;
		}
		f=NewFind(phoneIdx, AFK_APPS);
		f->index=1;
		FillDirFd(p->apps[0].name, fd);
		*out=(HANDLE)f;
		AppleUnlock();
		return TRUE;
	}
	if (kind==AR_PANICS) {
		p=PhoneAfterUnlock(phoneIdx, phoneKey);
		if (!p)
			return FALSE;
		BOOL already=p->panicBusy;
		if (!PanicReady(p))
			EnsurePanicAfc(p);
		if (!PanicReady(p) && p->panicBusy && !already)
			PanicWaitUi(p, APPLE_PANIC_UI_WAIT_MS);
		AppleLock();
		p=PhoneAfterUnlock(phoneIdx, phoneKey);
		if (!p) {
			AppleUnlock();
			return FALSE;
		}
		if (!PanicReady(p)) {
			if (p->panicBusy) {
				f=NewFind(phoneIdx, AFK_PANIC_WAIT);
				if (!f) {
					AppleUnlock();
					return FALSE;
				}
				FillPanicWaitFd(fd);
				*out=(HANDLE)f;
				AppleUnlock();
				WCHAR note[180];
				wcslcpy(note, GetPluginUiLanguage()==1
					? L"Журналы читаются в фоне. Обновите папку."
					: L"Logs are loading in the background. Refresh the folder.", 180);
				LogProcT(PluginNumber, MSGTYPE_DETAILS, note);
				MdLogAt(1, "panic list background");
				return TRUE;
			}
			AppleUnlock();
			return FALSE;
		}
		f=NewFind(phoneIdx, AFK_PANIC_CACHE);
		if (!f) {
			AppleUnlock();
			return FALSE;
		}
		f->index=1;
		*fd=p->panicEnt[0];
		*out=(HANDLE)f;
		AppleUnlock();
		return TRUE;
	}
	if (kind==AR_PHOTOS || kind==AR_PHOTOS_REL) {
		ApplePhotosBind();
		if (!EnsureSession(p) || !p->afc) {
			PhoneUnpinAfc(p);
			return FALSE;
		}
		WCHAR key[80];
		PhoneKey(p, key, 80);
		const char* virt=(kind==AR_PHOTOS) ? "" : afcPath;
		WIN32_FIND_DATAW* ents=NULL;
		int nent=0;
		int ru=GetPluginUiLanguage()==1;
		BOOL ok=ApplePhotosList(p->afc, key, virt, ru, &ents, &nent);
		PhoneUnpinAfc(p);
		if (!ok || nent<=0) {
			free(ents);
			return FALSE;
		}
		AppleLock();
		phoneIdx=(int)(p-g_phones);
		f=NewFind(phoneIdx, AFK_AFC);
		if (!f) {
			free(ents);
			AppleUnlock();
			return FALSE;
		}
		f->ents=ents;
		f->nent=nent;
		f->index=1;
		*fd=ents[0];
		*out=(HANDLE)f;
		AppleUnlock();
		return TRUE;
	}

	p=PhoneAfterUnlock(phoneIdx, phoneKey);
	if (!p)
		return FALSE;
	afc_connection conn=NULL;
	if (!ResolveAfc(p, relPath, &conn, afcPath, 1024, FALSE) || !conn)
		return FALSE;
	/* Read every name and close the directory before returning. Total Commander
	   keeps the find handle while F5 runs; an open AFC directory blocks the write. */
	WIN32_FIND_DATAW* ents=NULL;
	int nent=SnapshotAfcDir(conn, afcPath, &ents);
	if (nent<=0) {
		free(ents);
		return FALSE;
	}
	AppleLock();
	f=NewFind(phoneIdx, AFK_AFC);
	if (!f) {
		free(ents);
		AppleUnlock();
		return FALSE;
	}
	f->ents=ents;
	f->nent=nent;
	f->index=1;
	*fd=ents[0];
	*out=(HANDLE)f;
	AppleUnlock();
	return TRUE;
}

BOOL AppleMdFindNext(HANDLE h, WIN32_FIND_DATAW* fd)
{
	AppleFind* f=(AppleFind*)h;
	if (!f || f->magic!=APPLE_FIND_MAGIC)
		return FALSE;
	AppleLock();
	if (f->phone<0 || f->phone>=g_nphones) {
		AppleUnlock();
		return FALSE;
	}
	ApplePhone* p=&g_phones[f->phone];
	if (f->kind==AFK_ROOT) {
		if (f->index==1) {
			FillDirFd(APPLE_APPS, fd);
			f->index=2;
			AppleUnlock();
			return TRUE;
		}
		if (f->index==2) {
			FillDirFd(APPLE_PANICS, fd);
			f->index=3;
			AppleUnlock();
			return TRUE;
		}
		AppleUnlock();
		return FALSE;
	}
	if (f->kind==AFK_APPS) {
		if (f->index>=p->napps) {
			AppleUnlock();
			return FALSE;
		}
		FillDirFd(p->apps[f->index].name, fd);
		f->index++;
		AppleUnlock();
		return TRUE;
	}
	if (f->kind==AFK_PANIC_WAIT) {
		AppleUnlock();
		return FALSE;
	}
	if (f->kind==AFK_PANIC_CACHE) {
		if (!p->panicEnt || f->index>=p->nPanicEnt) {
			AppleUnlock();
			return FALSE;
		}
		*fd=p->panicEnt[f->index];
		f->index++;
		AppleUnlock();
		return TRUE;
	}
	if (f->ents) {
		if (f->index>=f->nent) {
			AppleUnlock();
			return FALSE;
		}
		*fd=f->ents[f->index];
		f->index++;
		AppleUnlock();
		return TRUE;
	}
	AppleUnlock();
	return FALSE;
}

void AppleMdFindClose(HANDLE h)
{
	AppleFind* f=(AppleFind*)h;
	if (!f || f->magic!=APPLE_FIND_MAGIC)
		return;
	AppleLock();
	if (f->ents)
		free(f->ents);
	f->ents=NULL;
	f->magic=0;
	free(f);
	AppleUnlock();
}

int AppleMdLoadPhotoThumb(LPCWSTR deviceName, LPCWSTR relPath, WCHAR* localJpeg, int cch)
{
	if (!deviceName || !relPath || !localJpeg || cch<=0)
		return 0;
	localJpeg[0]=0;
	WCHAR appName[128];
	char parsed[1024];
	int kind=ParseAppleRel(relPath, appName, 128, parsed, 1024);
	if (kind!=AR_PHOTOS_REL)
		return 0;
	ApplePhotosBind();
	AppleLock();
	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		AppleUnlock();
		return 0;
	}
	WCHAR key[80];
	PhoneKey(p, key, 80);
	XferAddKind(p, 1, 1);
	AppleUnlock();
	BOOL ok=FALSE;
	if (EnsureSession(p) && p->afc)
		ok=ApplePhotosLoadThumb(p->afc, key, parsed, localJpeg, cch);
	PhoneUnpinAfc(p);
	return ok ? 1 : 0;
}

int AppleMdGetFile(LPCWSTR deviceName, LPCWSTR relPath, LPCWSTR localPath, ULONGLONG totalHint, FILETIME* mtime)
{
	WCHAR appName[128];
	char parsed[1024];
	int kind=ParseAppleRel(relPath, appName, 128, parsed, 1024);
	AppleLock();
	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		AppleUnlock();
		return FS_FILE_READERROR;
	}
	WCHAR key[80];
	PhoneKey(p, key, 80);
	XferAddKind(p, 1, 1);
	AppleUnlock();

	if (kind==AR_PHOTOS || kind==AR_PHOTOS_REL) {
		ApplePhotosBind();
		if (!EnsureSession(p) || !p->afc || !ApplePhotosEnsure(p->afc, key, GetPluginUiLanguage()==1)) {
			PhoneUnpinAfc(p);
			return FS_FILE_NOTFOUND;
		}
	}
	afc_connection conn=NULL;
	char afcPath[1024];
	if (!ResolveAfc(p, relPath, &conn, afcPath, 1024, FALSE) || !conn) {
		PhoneUnpinAfc(p);
		return kind==AR_PHOTOS_REL ? FS_FILE_NOTFOUND : FS_FILE_READERROR;
	}
	afc_file_ref ref=0;
	int xferKind=XferKindOf(p, conn);
	if (xferKind<=0)
		xferKind=1;
	if (xferKind!=1) {
		AppleLock();
		XferAddKind(p, xferKind, 1);
		XferAddKind(p, 1, -1);
		AppleUnlock();
	}
	AfcIoLock();
	if (pAFCFileRefOpen(conn, afcPath, 1, &ref)!=0) {
		char line[300];
		_snprintf_s(line, countof(line), _TRUNCATE, "apple get open fail %s", afcPath);
		MdLog(line);
		AfcIoUnlock();
		AppleLock();
		XferAddKind(p, xferKind, -1);
		AppleUnlock();
		return FS_FILE_NOTFOUND;
	}
	HANDLE out=CreateFileT((WCHAR*)localPath, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0, NULL);
	if (out==INVALID_HANDLE_VALUE) {
		char line[160];
		_snprintf_s(line, countof(line), _TRUNCATE, "apple get local create fail err=%lu", (unsigned long)GetLastError());
		MdLog(line);
		SafeAfcFileClose(conn, ref);
		AfcIoUnlock();
		AppleLock();
		XferAddKind(p, xferKind, -1);
		AppleUnlock();
		return FS_FILE_WRITEERROR;
	}
	{
		char line[300];
		_snprintf_s(line, countof(line), _TRUNCATE, "apple get start size=%llu path=%s",
			(unsigned long long)totalHint, afcPath);
		MdLogAt(1, line);
	}
	WCHAR remoteDisp[wdirtypemax];
	wcslcpy(remoteDisp, L"\\", wdirtypemax-1);
	wcslcat(remoteDisp, deviceName ? deviceName : L"", wdirtypemax-1);
	if (relPath && relPath[0]) {
		wcslcat(remoteDisp, L"\\", wdirtypemax-1);
		wcslcat(remoteDisp, relPath, wdirtypemax-1);
	}

	char buf[64*1024];
	int result=FS_FILE_OK;
	ULONGLONG totalcopied=0;
	DWORD lasttime=GetTickCount();
	__try {
		ULONGLONG realSz=0;
		if (PhotoStat(conn, afcPath, &realSz, NULL, NULL)==1 && realSz)
			totalHint=realSz;
		for (;;) {
			size_t n=sizeof(buf);
			if (!pAFCFileRefRead || pAFCFileRefRead(conn, ref, buf, &n)!=0) {
				result=FS_FILE_READERROR;
				break;
			}
			if (n==0)
				break;
			if (n>sizeof(buf)) {
				result=FS_FILE_READERROR;
				break;
			}
			DWORD left=(DWORD)n;
			char* pbuf=buf;
			while (left>0) {
				DWORD wr=0;
				if (!WriteFile(out, pbuf, left, &wr, NULL) || wr==0) {
					result=FS_FILE_WRITEERROR;
					break;
				}
				totalcopied+=wr;
				pbuf+=wr;
				left-=wr;
			}
			if (result!=FS_FILE_OK)
				break;
			DWORD thistime=GetTickCount();
			if ((thistime-lasttime)>100) {
				lasttime=thistime;
				int percent=0;
				if (totalHint)
					percent=(int)((totalcopied*100)/totalHint);
				if (ProgressCheck(remoteDisp, (WCHAR*)localPath, percent)) {
					result=FS_FILE_USERABORT;
					break;
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		result=FS_FILE_READERROR;
	}
	if (result==FS_FILE_OK && totalHint!=0 && totalcopied!=totalHint)
		result=FS_FILE_READERROR;

	SafeAfcFileClose(conn, ref);
	AfcIoUnlock();
	AppleLock();
	XferAddKind(p, xferKind, -1);
	AppleUnlock();
	if (mtime && result==FS_FILE_OK &&
		!(mtime->dwHighDateTime==FT_NO_TIME_HIGH))
		SetFileTime(out, NULL, NULL, mtime);
	CloseHandle(out);
	if (result!=FS_FILE_OK)
		DeleteFileT((WCHAR*)localPath);
	{
		char line[300];
		_snprintf_s(line, countof(line), _TRUNCATE, "apple get end res=%d copied=%llu/%llu path=%s",
			result, (unsigned long long)totalcopied, (unsigned long long)totalHint, afcPath);
		MdLogAt(result==FS_FILE_OK ? 1 : 0, line);
	}
	return result;
}

#define AFC_DELETE_MAX_DEPTH 100

static BOOL AfcDeleteTreeDepth(afc_connection conn, const char* path, int depth)
{
	int blocked=0;
	if (depth>AFC_DELETE_MAX_DEPTH)
		return FALSE;
	if (!conn || !path || !path[0] || !pAFCRemovePath)
		return FALSE;
	if (PathLooksLikeDir(conn, path) && pAFCDirectoryOpen && pAFCDirectoryRead) {
		afc_directory dir=NULL;
		if (pAFCDirectoryOpen(conn, path, &dir)==0 && dir) {
			for (;;) {
				char* name=NULL;
				if (pAFCDirectoryRead(conn, dir, &name)!=0 || !name || !name[0])
					break;
				if (!strcmp(name, ".") || !strcmp(name, ".."))
					continue;
				char child[1024];
				if (AfcJoinChild(child, countof(child), path, name, TRUE)<0) {
					blocked=1;
					break;
				}
				if (!AfcDeleteTreeDepth(conn, child, depth+1)) {
					blocked=1;
					break;
				}
			}
			if (pAFCDirectoryClose)
				pAFCDirectoryClose(conn, dir);
		} else
			blocked=1;
	}
	if (!AfcDirDeleteOk(blocked))
		return FALSE;
	return pAFCRemovePath(conn, path)==0;
}

static BOOL AfcDeleteTree(afc_connection conn, const char* path)
{
	return AfcDeleteTreeDepth(conn, path, 0);
}

BOOL AppleMdDelete(LPCWSTR deviceName, LPCWSTR relPath)
{
	WCHAR app[128];
	char afcPath[1024];
	int kind=ParseAppleRel(relPath, app, 128, afcPath, 1024);
	if (kind<=AR_ROOT || kind==AR_PHOTOS || kind==AR_APPS || kind==AR_APP || kind==AR_PANICS)
		return FALSE;
	if (kind==AR_PHOTOS_REL) {
		ApplePhotosBind();
		AppleLock();
		ApplePhone* ph=FindPhoneByName(deviceName);
		if (!ph) {
			AppleUnlock();
			return FALSE;
		}
		WCHAR key[80];
		PhoneKey(ph, key, 80);
		XferAddKind(ph, 1, 1);
		AppleUnlock();
		if (!EnsureSession(ph) || !ph->afc) {
			PhoneUnpinAfc(ph);
			return FALSE;
		}
		BOOL okEns=ApplePhotosEnsure(ph->afc, key, GetPluginUiLanguage()==1);
		char real[1024];
		BOOL okRes=okEns && ApplePhotosResolve(key, afcPath, real, 1024);
		int err=-1;
		if (okRes && ph->afc && pAFCRemovePath) {
			AfcIoLock();
			__try {
				err=pAFCRemovePath(ph->afc, real);
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				err=-1;
			}
			AfcIoUnlock();
		}
		PhoneUnpinAfc(ph);
		if (!okRes) {
			if (!okEns)
				MdLog("photos delete ensure fail");
			else
				MdLog("photos delete resolve fail");
			return FALSE;
		}
		char line[240];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "photos delete err=%d %s", err, real);
		MdLogAt(err!=0 ? 0 : 2, line);
		if (!PhotoDeleteOk(err, 0))
			return FALSE;
		ApplePhotosTombstone(key, real);
		return TRUE;
	}
	AppleLock();
	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		AppleUnlock();
		return FALSE;
	}
	XferAddKind(p, 1, 1);
	AppleUnlock();
	afc_connection conn=NULL;
	BOOL ok=FALSE;
	if (ResolveAfc(p, relPath, &conn, afcPath, 1024, TRUE) && conn) {
		AfcIoLock();
		ok=AfcDeleteTree(conn, afcPath);
		AfcIoUnlock();
		if (!ok)
			SetPhoneLastError(p, L"Удаление", L"Delete", 0xE8000001, L"Не удалось удалить файл через AFC.", L"Failed to delete file via AFC.");
	}
	PhoneUnpinAfc(p);
	return ok;
}

BOOL AppleMdMkDir(LPCWSTR deviceName, LPCWSTR relPath)
{
	WCHAR app[128];
	char afcPath[1024];
	int kind=ParseAppleRel(relPath, app, 128, afcPath, 1024);
	if (kind<=AR_ROOT || kind==AR_PHOTOS || kind==AR_PHOTOS_REL || kind==AR_APPS || kind==AR_APP ||
		kind==AR_PANICS || kind==AR_PANICS_REL)
		return FALSE;
	if (!pAFCDirectoryCreate)
		return FALSE;
	AppleLock();
	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		AppleUnlock();
		return FALSE;
	}
	XferAddKind(p, 1, 1);
	AppleUnlock();
	afc_connection conn=NULL;
	BOOL ok=FALSE;
	if (ResolveAfc(p, relPath, &conn, afcPath, 1024, TRUE) && conn)
		ok=(pAFCDirectoryCreate(conn, afcPath)==0);
	PhoneUnpinAfc(p);
	return ok;
}

static const char* AfcBaseName(const char* path)
{
	if (!path || !path[0])
		return "";
	const char* slash=strrchr(path, '/');
	if (slash && slash[1])
		return slash+1;
	return path;
}

static BOOL AfcOpenWrite(afc_connection conn, const char* path, afc_file_ref* ref)
{
	*ref=0;
	if (!conn || !path || !path[0] || !strcmp(path, ".") || !strcmp(path, "/"))
		return FALSE;
	static const unsigned long long modes[]={3ull, 4ull, 2ull};
	for (int i=0;i<(int)(sizeof(modes)/sizeof(modes[0]));i++) {
		if (SafeAfcFileOpen(conn, path, modes[i], ref)==0 && *ref)
			return TRUE;
		*ref=0;
	}
	return FALSE;
}

static BOOL AfcPathExists(afc_connection conn, const char* path)
{
	if (!conn || !path || !path[0] || !pAFCFileInfoOpen)
		return FALSE;
	afc_dictionary dict=NULL;
	int err=-1;
	__try {
		err=pAFCFileInfoOpen(conn, path, &dict);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		err=-1;
		dict=NULL;
	}
	if (err!=0 || !dict)
		return FALSE;
	AfcDictClose(dict);
	return TRUE;
}

static BOOL AfcWithSuffix(char* dst, size_t dstcch, const char* path, const char* suffix)
{
	size_t n, s;
	if (!dst || !path || !path[0] || !suffix)
		return FALSE;
	n=strlen(path);
	s=strlen(suffix);
	if (n+s>=dstcch)
		return FALSE;
	memcpy(dst, path, n);
	memcpy(dst+n, suffix, s+1);
	return TRUE;
}

static int SafeAfcRename(afc_connection conn, const char* from, const char* to)
{
	afc_error_t err;
	if (!pAFCRenamePath || !conn || !from || !from[0] || !to || !to[0])
		return -1;
	err=1;
	__try { err=pAFCRenamePath(conn, from, to); }
	__except(EXCEPTION_EXECUTE_HANDLER) { err=1; }
	return err==0 ? 0 : -1;
}

/* New bytes are already in part. Dest is removed only after part has its name. */
static int AfcCommitReplace(afc_connection conn, const char* part, const char* dest)
{
	char bak[1024];
	struct ReplaceAct act;
	int parkOk=0, moveOk=0, unparkOk=1;
	if (!part || !part[0] || !dest || !dest[0])
		return 0;
	if (!AfcWithSuffix(bak, sizeof bak, dest, ".mdold"))
		return 0;
	if (!pAFCRenamePath)
		MdLog("put replace no AFCRenamePath");
	else if (SafeAfcRename(conn, dest, bak)==0) {
		parkOk=1;
		if (SafeAfcRename(conn, part, dest)==0)
			moveOk=1;
	}
	ReplaceDrops(parkOk, moveOk, 1, &act);
	if (act.unpark)
		unparkOk=SafeAfcRename(conn, bak, dest)==0;
	ReplaceDrops(parkOk, moveOk, unparkOk, &act);
	if (act.drop_temp && pAFCRemovePath) {
		__try { pAFCRemovePath(conn, part); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if (act.drop_backup && pAFCRemovePath) {
		__try { pAFCRemovePath(conn, bak); } __except(EXCEPTION_EXECUTE_HANDLER) {}
	}
	if (moveOk)
		return 1;
	if (parkOk && !unparkOk) {
		MdLog("put replace restore failed");
		return -1;
	}
	return 0;
}

static int AfcFillCands(afc_connection conn, const char* hinted, const char** cand, int maxc,
	char* pSlash, size_t slashcch, char* pDocs, size_t docscch)
{
	const char* name;
	int n=0;
	if (!conn || !hinted || !cand || maxc<1)
		return 0;
	name=AfcBaseName(hinted);
	if (!name[0] || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, ".."))
		return 0;
	while (*hinted=='/')
		hinted++;
	if (hinted[0] && n<maxc)
		cand[n++]=hinted;
	if (hinted[0] && n<maxc && AfcJoinSlash(pSlash, slashcch, "", hinted))
		cand[n++]=pSlash;
	if (!strchr(hinted, '/') && n<maxc &&
		PathLooksLikeDir(conn, "Documents") &&
		AfcJoinSlash(pDocs, docscch, "Documents", name) &&
		strcmp(hinted, pDocs)!=0)
		cand[n++]=pDocs;
	return n;
}

static BOOL AfcOpenWriteAny(afc_connection conn, const char* hinted, afc_file_ref* ref, char* used, int usedcch)
{
	char pDocs[512];
	char pSlash[512];
	const char* cand[4];
	int n, i;
	*ref=0;
	if (used && usedcch>0)
		used[0]=0;
	n=AfcFillCands(conn, hinted, cand, 4, pSlash, sizeof pSlash, pDocs, sizeof pDocs);
	for (i=0;i<n;i++) {
		if (AfcOpenWrite(conn, cand[i], ref)) {
			if (used)
				AfcCopyStr(used, (size_t)usedcch, cand[i]);
			return TRUE;
		}
	}
	return FALSE;
}

static void PutLock(volatile BOOL* locked)
{
	AppleLock();
	if (locked)
		*locked=TRUE;
}

static void PutUnlock(volatile BOOL* locked)
{
	if (locked) {
		if (!*locked)
			return;
		*locked=FALSE;
	}
	AppleUnlock();
}

static int AppleMdPutFileWork(LPCWSTR deviceName, LPCWSTR relPath, LPCWSTR localPath, BOOL overwrite,
	volatile ApplePhone** xferPhone, volatile BOOL* locked, volatile BOOL* ioHeld)
{
	WCHAR app[128];
	char afcPath[1024];
	int kind=ParseAppleRel(relPath, app, 128, afcPath, 1024);
	if (kind!=AR_APP_REL)
		return FS_FILE_NOTSUPPORTED;
	if (!pAFCFileRefWrite)
		return FS_FILE_NOTSUPPORTED;
	PutLock(locked);
	ApplePhone* p=FindPhoneByName(deviceName);
	if (!p) {
		PutUnlock(locked);
		return FS_FILE_WRITEERROR;
	}
	XferAddKind(p, 1, 1);
	PutUnlock(locked);
	/* CreateHouseArrest / StartService must run without AppleLock:
	   the device run loop takes the same lock. */
	afc_connection conn=NULL;
	if (!ResolveAfc(p, relPath, &conn, afcPath, 1024, TRUE) || !conn) {
		PhoneUnpinAfc(p);
		MdLog("put no session");
		SetPhoneLastError(p, L"Загрузка в приложение", L"Upload to app", 0xE8000001, L"house_arrest не открылся.", L"house_arrest service failed to open.");
		return FS_FILE_WRITEERROR;
	}
	PutLock(locked);
	XferAddKind(p, 1, -1);
	p=FindPhoneByName(deviceName);
	if (!p || p->xferGone) {
		PutUnlock(locked);
		return FS_FILE_WRITEERROR;
	}
	AppleApp* a=FindAppByName(p, app);
	if (!a || !p->appAfc || p->appAfc!=conn || _stricmp(p->appBundle, a->bundle)!=0) {
		PutUnlock(locked);
		return FS_FILE_WRITEERROR;
	}
	p->appXfer++;
	if (xferPhone)
		*xferPhone=p;
	PutUnlock(locked); /* unlock around I/O. appXfer pins the connection. */
	AfcIoLock();
	if (ioHeld)
		*ioHeld=TRUE;
	if (!overwrite && pAFCFileInfoOpen) {
		afc_dictionary dict=NULL;
		int infoErr=-1;
		__try { infoErr=pAFCFileInfoOpen(conn, afcPath, &dict); }
		__except(EXCEPTION_EXECUTE_HANDLER) { infoErr=-1; dict=NULL; }
		if (infoErr==0 && dict) {
			AfcDictClose(dict);
			return FS_FILE_EXISTS;
		}
	}
	HANDLE in=CreateFileT((WCHAR*)localPath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (in==INVALID_HANDLE_VALUE)
		return FS_FILE_READERROR;
	afc_file_ref ref=0;
	char usedPath[1024];
	char opened[1024];
	int replacing=0;
	usedPath[0]=0;
	opened[0]=0;
	if (overwrite && AfcPathExists(conn, afcPath)) {
		replacing=1;
		/* shortcut: a user file named x.part is truncated by the upload temp, keep both when a leftover can be told from a real file. */
		if (!AfcWithSuffix(opened, sizeof opened, afcPath, ".part") || !AfcOpenWrite(conn, opened, &ref)) {
			char line[300];
			_snprintf_s(line, countof(line), _TRUNCATE, "put fail %s", afcPath);
			MdLog(line);
			CloseHandle(in);
			SetPhoneLastError(p, L"Загрузка в приложение", L"Upload to app", 0xE8000002, L"Не удалось открыть файл на устройстве.", L"Failed to open file on device.");
			return FS_FILE_WRITEERROR;
		}
	} else if (!AfcOpenWriteAny(conn, afcPath, &ref, usedPath, 1024)) {
		char line[300];
		_snprintf_s(line, countof(line), _TRUNCATE, "put fail %s", afcPath);
		MdLog(line);
		CloseHandle(in);
		SetPhoneLastError(p, L"Загрузка в приложение", L"Upload to app", 0xE8000002, L"Не удалось открыть файл на устройстве.", L"Failed to open file on device.");
		return FS_FILE_WRITEERROR;
	} else {
		if (usedPath[0])
			strcpy_s(afcPath, usedPath);
		AfcCopyStr(opened, sizeof opened, afcPath);
	}

	WCHAR remoteDisp[wdirtypemax];
	wcslcpy(remoteDisp, L"\\", wdirtypemax-1);
	wcslcat(remoteDisp, deviceName ? deviceName : L"", wdirtypemax-1);
	if (relPath && relPath[0]) {
		wcslcat(remoteDisp, L"\\", wdirtypemax-1);
		wcslcat(remoteDisp, relPath, wdirtypemax-1);
	}

	DWORD sizeHigh=0;
	DWORD sizeLow=GetFileSize(in, &sizeHigh);
	ULONGLONG totalsize=((ULONGLONG)sizeHigh<<32) | (ULONGLONG)sizeLow;
	{
		char line[300];
		_snprintf_s(line, countof(line), _TRUNCATE, "apple put start overwrite=%d size=%llu path=%s",
			overwrite ? 1 : 0, (unsigned long long)totalsize, afcPath);
		MdLogAt(1, line);
	}
	ULONGLONG totalcopied=0;
	DWORD lasttime=GetTickCount();
	char buf[64*1024];
	int result=FS_FILE_OK;
	for (;;) {
		DWORD rd=0;
		if (!ReadFile(in, buf, sizeof(buf), &rd, NULL)) {
			result=FS_FILE_READERROR;
			break;
		}
		if (rd==0)
			break;
		if (rd>sizeof(buf)) {
			result=FS_FILE_READERROR;
			break;
		}
		int werr=SafeAfcFileWrite(conn, ref, buf, (size_t)rd);
		if (werr!=0) {
			char line[80];
			_snprintf_s(line, countof(line), _TRUNCATE, "put write err=%d n=%lu", werr, (unsigned long)rd);
			MdLog(line);
			result=FS_FILE_WRITEERROR;
			break;
		}
		totalcopied+=rd;
		DWORD thistime=GetTickCount();
		if ((thistime-lasttime)>100) {
			lasttime=thistime;
			int percent=0;
			if (totalsize)
				percent=(int)((totalcopied*100)/totalsize);
			if (ProgressCheck((WCHAR*)localPath, remoteDisp, percent)) {
				result=FS_FILE_USERABORT;
				break;
			}
		}
	}
	if (result==FS_FILE_OK && totalsize!=0 && totalcopied!=totalsize)
		result=FS_FILE_WRITEERROR;

	SafeAfcFileClose(conn, ref);
	if (result!=FS_FILE_OK) {
		if (opened[0] && pAFCRemovePath) {
			__try { pAFCRemovePath(conn, opened); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		}
	} else if (replacing) {
		int rep=AfcCommitReplace(conn, opened, afcPath);
		if (rep!=1) {
			result=FS_FILE_WRITEERROR;
			if (rep<0)
				SetPhoneLastError(p, L"Загрузка в приложение", L"Upload to app", 0xE8000002,
					L"Прежний файл лежит рядом под временным именем.",
					L"The previous file is beside it under a temporary name.");
			else
				SetPhoneLastError(p, L"Загрузка в приложение", L"Upload to app", 0xE8000002,
					L"Прежний файл на месте.",
					L"The previous file is still there.");
		}
	}
	CloseHandle(in);
	{
		char line[300];
		_snprintf_s(line, countof(line), _TRUNCATE, "apple put end res=%d copied=%llu/%llu path=%s",
			result, (unsigned long long)totalcopied, (unsigned long long)totalsize, afcPath);
		MdLogAt(result==FS_FILE_OK ? 1 : 0, line);
	}
	/* appXfer is dropped by AppleMdPutFile. */
	return result;
}

int AppleMdPutFile(LPCWSTR deviceName, LPCWSTR relPath, LPCWSTR localPath, BOOL overwrite)
{
	/* Volatile so the except handler sees writes from the try block. */
	volatile ApplePhone* xferPhone=NULL;
	volatile BOOL locked=FALSE;
	volatile BOOL ioHeld=FALSE;
	int r=FS_FILE_WRITEERROR;
	__try {
		r=AppleMdPutFileWork(deviceName, relPath, localPath, overwrite, &xferPhone, &locked, &ioHeld);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		MdLog("put exception");
		r=FS_FILE_WRITEERROR;
		if (ioHeld) {
			ioHeld=FALSE;
			AfcIoUnlock();
		}
	}
	if (ioHeld) {
		ioHeld=FALSE;
		AfcIoUnlock();
	}
	ApplePhone* p=(ApplePhone*)xferPhone;
	xferPhone=NULL;
	BOOL wasLocked=(BOOL)locked;
	locked=FALSE;
	if (p) {
		if (!wasLocked)
			AppleLock();
		if (p->appXfer>0)
			p->appXfer--;
		SweepGonePhones();
		AppleUnlock();
	} else if (wasLocked) {
		AppleUnlock();
	}
	return r;
}

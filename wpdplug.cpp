// wpdplug.cpp : Definiert den Einstiegspunkt f�r die DLL-Anwendung.
//

#include <PortableDeviceApi.h>
#include <PortableDevice.h>
#include <new>
#include <stdio.h>
#include <wchar.h>
#include <Dbt.h>
#include <GdiPlus.h>
#include "wpdplug.h"
#include "cunicode.h"
#include "fsplugin.h"
#include "utils.h"
#include "connectionsettings.h"
#include "wpdplug_int.h"
#include "apple_md.h"
#include "apple_photos.h"
#include "wpd_rename_ok.h"
#include "keep_file.h"

#define DefPluginTitle PLUGIN_DISPLAY_NAME

CRITICAL_SECTION g_cs;
static BOOL g_csInit=FALSE;
volatile LONG g_abort=0;
volatile LONG g_contentStop=0;
TransferScope* TransferScope::s_head=NULL;
CRITICAL_SECTION TransferScope::s_cs;

WCHAR DefaultIniNameW[MAX_PATH];
HINSTANCE hInst;
tProgressProc ProgressProc;
tLogProc LogProc;
tRequestProc RequestProc;
tProgressProcW ProgressProcW;
tLogProcW LogProcW;
tRequestProcW RequestProcW;
int PluginNumber;
BOOL connected=false;
BOOL DeviceEventReceived=false;   // if true, we need to re-scan all devices
volatile LONG g_cacheDirty=0;

void MarkObjectCacheDirty(void)
{
	InterlockedExchange(&g_cacheDirty, 1);
}

#define NUM_OBJECTS_TO_REQUEST 128

BOOL LoadAllDevices();
void FreeAllDevices();
void FreeDeviceList();
void LogWpdError(LPCWSTR context, HRESULT hr);

ULONG_PTR GdiPlusToken=0;

BOOL GdiPlusInitialize()
{
	if (GdiPlusToken)
		return true;

	Gdiplus::GdiplusStartupInput Gsi;
	memset(&Gsi,0,sizeof(Gsi));
	Gsi.GdiplusVersion=1;
	if (Gdiplus::GdiplusStartup(&GdiPlusToken,&Gsi,NULL)!=0)
        GdiPlusToken=0;
	return (GdiPlusToken!=0);
}

void ShutdownGdiPlus()   // do NOT call this from DLL_PROCESS_DETACH!
{
	if (GdiPlusToken) {
		Gdiplus::GdiplusShutdown(GdiPlusToken);
		GdiPlusToken=0;
	}
}

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
					 )
{
	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
		hInst=(HINSTANCE)hModule;
		InitializeCriticalSection(&g_cs);
		g_csInit=TRUE;
		TransferScope::Init();
		break;
	case DLL_THREAD_ATTACH:
	case DLL_THREAD_DETACH:
		break;
	case DLL_PROCESS_DETACH:
		TransferScope::Uninit();
		/* g_cs deleted in FsContentPluginUnloading */
		break;
	}
    return TRUE;
}

// maxlen is the destination buffer size including the terminating 0
char* strlcpy(char* p,const char* p2,int maxlen)
{
	if (!p || maxlen<=0)
		return p;
	if (!p2) {
		p[0]=0;
		return p;
	}
	strncpy_s(p,maxlen,p2,_TRUNCATE);
	return p;
}

char* strlcat(char* p,const char* p2,int maxlen)
{
	if (!p || !p2 || maxlen<=0)
		return p;
	strncat_s(p,maxlen,p2,_TRUNCATE);
	return p;
}

typedef struct {
	WCHAR Path[wdirtypemax];
	WCHAR LastFoundName[wdirtypemax];
	IEnumPortableDeviceObjectIDs* pEnumObjectIDs;
	IPortableDeviceKeyCollection* pPropertiesToRead;
	IPortableDeviceProperties* pProperties;
	DWORD pPnpDeviceLastRead;
	LPWSTR szObjectIDArray[NUM_OBJECTS_TO_REQUEST];
	IPortableDeviceValues* szObjectValues[NUM_OBJECTS_TO_REQUEST];
	DWORD szObjectIDsFetched;
	DWORD szObjectIDLastRead;
	int LocalTime;
	DWORD listedCount;
	int listKind;
	HANDLE appleFind;
} tLastFindStuct,*pLastFindStuct;

BOOL initialized=FALSE;
BOOL firstinitialized=FALSE;
BOOL weInitializedCOM=FALSE;
IPortableDeviceManager* pDevMgr=NULL;
PWSTR* StoredPnpDeviceIDs=NULL;   // keep them globally!
PWSTR* StoredPnPFriendlyNames=NULL;
IPortableDevice** StoredDevices=NULL;
LPWSTR* StoredEventCookies=NULL;
static LONG* StoredDeviceBusy=NULL;
DWORD StoredNumIds=0;

struct WpdDeviceDiag {
	int accessMode;         /* 1=RW, 2=RO, 0=failed, -1=unknown */
	HRESULT lastOpenHr;
	WCHAR lastErrorOp[128];
	WCHAR lastErrorTime[16];
	DWORD lastErrorCode;
	WCHAR lastErrorMsg[256];
};
static WpdDeviceDiag* StoredDeviceDiag=NULL;

void SetWpdLastError(DWORD idx, LPCWSTR op, DWORD code, LPCWSTR msg)
{
	if (!StoredDeviceDiag || idx>=StoredNumIds)
		return;
	SYSTEMTIME st;
	GetLocalTime(&st);
	swprintf_s(StoredDeviceDiag[idx].lastErrorTime, countof(StoredDeviceDiag[idx].lastErrorTime), L"%02d:%02d", st.wHour, st.wMinute);
	wcslcpy(StoredDeviceDiag[idx].lastErrorOp, op ? op : L"", countof(StoredDeviceDiag[idx].lastErrorOp));
	StoredDeviceDiag[idx].lastErrorCode=code;
	wcslcpy(StoredDeviceDiag[idx].lastErrorMsg, msg ? msg : L"", countof(StoredDeviceDiag[idx].lastErrorMsg));
}
static __declspec(thread) int t_pluginLockHeld=0;

PWSTR FindPnpIdByPath(LPCWSTR path)
{
	if (!path)
		return NULL;
	WCHAR name[MAX_PATH];
	const WCHAR* p=path;
	if (p[0]=='\\')
		p++;
	wcslcpy(name,p,MAX_PATH-1);
	WCHAR* slash=wcschr(name,'\\');
	if (slash)
		slash[0]=0;
	for (DWORD i=0;i<StoredNumIds;i++) {
		if (StoredPnPFriendlyNames[i] && wcscmp(StoredPnPFriendlyNames[i],name)==0)
			return StoredPnpDeviceIDs[i];
	}
	return NULL;
}

HANDLE hDevNotify=NULL;
HWND hWndNotify=NULL;

void LockPlugin(void)
{
	if (!g_csInit)
		return;
	EnterCriticalSection(&g_cs);
	t_pluginLockHeld++;
}

void UnlockPlugin(void)
{
	if (!g_csInit)
		return;
	t_pluginLockHeld--;
	LeaveCriticalSection(&g_cs);
}

static DWORD FindStoredDeviceIndexByPath(LPCWSTR path)
{
	if (!path || !StoredPnPFriendlyNames)
		return (DWORD)-1;
	WCHAR name[MAX_PATH];
	const WCHAR* p=path;
	if (p[0]=='\\')
		p++;
	wcslcpy(name,p,MAX_PATH-1);
	WCHAR* slash=wcschr(name,'\\');
	if (slash)
		slash[0]=0;
	for (DWORD i=0;i<StoredNumIds;i++) {
		if (StoredPnPFriendlyNames[i] && wcscmp(StoredPnPFriendlyNames[i],name)==0)
			return i;
	}
	return (DWORD)-1;
}

static void TransferBegin(DWORD idx)
{
	if (idx!=(DWORD)-1 && StoredDeviceBusy)
		InterlockedIncrement(&StoredDeviceBusy[idx]);
}

static void TransferEnd(DWORD idx)
{
	if (idx!=(DWORD)-1 && StoredDeviceBusy)
		InterlockedDecrement(&StoredDeviceBusy[idx]);
}

static void WaitDeviceTransfersIdle(void)
{
	for (;;) {
		BOOL busy=FALSE;
		if (StoredDeviceBusy) {
			for (DWORD i=0;i<StoredNumIds;i++) {
				if (InterlockedCompareExchange(&StoredDeviceBusy[i],0,0)!=0) {
					busy=TRUE;
					break;
				}
			}
		}
		if (!busy)
			return;
		LeaveCriticalSection(&g_cs);
		Sleep(10);
		EnterCriticalSection(&g_cs);
	}
}

static __declspec(thread) int t_comDepth=0;
static __declspec(thread) BOOL t_comInitedByUs=FALSE;
static __declspec(thread) BOOL t_comOwnedByPlugin=FALSE;

BOOL EnsureComApartment(void)
{
	HRESULT hr=CoInitialize(NULL);
	if (hr==S_OK) {
		t_comInitedByUs=TRUE;
		t_comDepth++;
		return TRUE;
	}
	if (hr==S_FALSE) {
		t_comDepth++;
		return TRUE;
	}
	return FALSE;
}

void UninitComApartment(void)
{
	if (t_comDepth>0)
		t_comDepth--;
	if (t_comDepth==0 && t_comInitedByUs && !t_comOwnedByPlugin) {
		CoUninitialize();
		t_comInitedByUs=FALSE;
	}
}

ComApartmentGuard::ComApartmentGuard()
{
	m_ok=EnsureComApartment();
}

ComApartmentGuard::~ComApartmentGuard()
{
	UninitComApartment();
}

void TransferScope::Init(void)
{
	InitializeCriticalSection(&s_cs);
	s_head=NULL;
}

void TransferScope::Uninit(void)
{
	DeleteCriticalSection(&s_cs);
}

TransferScope::TransferScope(IPortableDevice* device)
{
	InterlockedExchange(&m_abort,0);
	m_device=NULL;
	m_next=NULL;
	if (device) {
		device->AddRef();
		m_device=device;
	}
	EnterCriticalSection(&s_cs);
	m_next=s_head;
	s_head=this;
	LeaveCriticalSection(&s_cs);
}

TransferScope::~TransferScope()
{
	IPortableDevice* d=NULL;
	EnterCriticalSection(&s_cs);
	TransferScope** pp=&s_head;
	while (*pp) {
		if (*pp==this) {
			*pp=m_next;
			break;
		}
		pp=&(*pp)->m_next;
	}
	d=m_device;
	m_device=NULL;
	m_next=NULL;
	LeaveCriticalSection(&s_cs);
	if (d)
		d->Release();
}

BOOL TransferScope::aborted() const
{
	return InterlockedCompareExchange(&m_abort,0,0)!=0;
}

void TransferScope::AbortAll(void)
{
	IPortableDevice* toCancel[16];
	int n=0;
	EnterCriticalSection(&s_cs);
	for (TransferScope* c=s_head;c;c=c->m_next) {
		InterlockedExchange(&c->m_abort,1);
		if (c->m_device && n<16) {
			c->m_device->AddRef();
			toCancel[n++]=c->m_device;
		}
	}
	LeaveCriticalSection(&s_cs);
	for (int i=0;i<n;i++) {
		toCancel[i]->Cancel();
		toCancel[i]->Release();
	}
}

IPortableDevice* FindStoredDeviceByPath(LPCWSTR path)
{
	if (!path || path[0]==0)
		return NULL;
	WCHAR name[MAX_PATH];
	const WCHAR* p=path;
	if (p[0]=='\\')
		p++;
	wcslcpy(name,p,MAX_PATH-1);
	WCHAR* slash=wcschr(name,'\\');
	if (slash)
		slash[0]=0;
	for (DWORD i=0;i<StoredNumIds;i++) {
		if (StoredPnPFriendlyNames[i] && wcscmp(StoredPnPFriendlyNames[i],name)==0)
			return StoredDevices[i];
	}
	return NULL;
}

void RequestAbort(void)
{
	InterlockedExchange(&g_abort,1);
	TransferScope::AbortAll();
}

void ResetAbort(void)
{
	InterlockedExchange(&g_abort,0);
}

BOOL IsAbortRequested(void)
{
	return InterlockedCompareExchange(&g_abort,0,0)!=0;
}

void SetContentStop(BOOL stop)
{
	InterlockedExchange(&g_contentStop, stop ? 1 : 0);
}

BOOL IsContentStop(void)
{
	return InterlockedCompareExchange(&g_contentStop,0,0)!=0;
}

int ProgressCheck(WCHAR* src, WCHAR* dst, int percent)
{
	BOOL held=t_pluginLockHeld>0;
	if (held)
		LeaveCriticalSection(&g_cs);
	int err=ProgressProcT(PluginNumber,src,dst,percent);
	if (held)
		EnterCriticalSection(&g_cs);
	if (err)
		RequestAbort();
	return err;
}

static BOOL IsWpdFolderContentType(REFGUID contentType)
{
	return IsEqualGUID(contentType, WPD_CONTENT_TYPE_FOLDER)
		|| IsEqualGUID(contentType, WPD_CONTENT_TYPE_FUNCTIONAL_OBJECT)
		|| IsEqualGUID(contentType, WPD_CONTENT_TYPE_AUDIO_ALBUM)
		|| IsEqualGUID(contentType, WPD_CONTENT_TYPE_IMAGE_ALBUM)
		|| IsEqualGUID(contentType, WPD_CONTENT_TYPE_VIDEO_ALBUM)
		|| IsEqualGUID(contentType, WPD_CONTENT_TYPE_MIXED_CONTENT_ALBUM);
}

static ULONGLONG MakeU64(DWORD low, DWORD high)
{
	return ((ULONGLONG)high << 32) | (ULONGLONG)low;
}

static BOOL IsWpdFolderObject(IPortableDeviceValues* pObjectProperties)
{
	if (!pObjectProperties)
		return TRUE;  // same fallback as before: treat unknown as a folder
	GUID contentType=GUID_NULL;
	HRESULT hr=pObjectProperties->GetGuidValue(WPD_OBJECT_CONTENT_TYPE,&contentType);
	if (FAILED(hr))
		return TRUE;
	return IsWpdFolderContentType(contentType);
}

void LogWpdError(LPCWSTR context, HRESULT hr)
{
	WCHAR buf[512];
	buf[0]=0;
	if (hr==HRESULT_FROM_WIN32(ERROR_BUSY) || hr==HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION)) {
		swprintf_s(buf, L"%s failed (0x%08X): device is in use by Explorer, Phone Link or another program. Close that access and retry.",
			context ? context : L"WPD", hr);
	} else if (hr==HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED) || hr==E_ACCESSDENIED) {
		swprintf_s(buf, L"%s failed (0x%08X): access denied. The device may be locked, in charging-only mode, or MTP may be disabled.",
			context ? context : L"WPD", hr);
	} else if (hr==HRESULT_FROM_WIN32(ERROR_NOT_READY) || hr==HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
		swprintf_s(buf, L"%s failed (0x%08X): device not ready or not found. Unlock the phone and set USB to File transfer (MTP).",
			context ? context : L"WPD", hr);
	} else {
		swprintf_s(buf, L"%s failed (0x%08X).", context ? context : L"WPD", hr);
	}
	LogProcT(PluginNumber, MSGTYPE_IMPORTANTERROR, buf);
}

static HRESULT CreateWpdClientInfo(IPortableDeviceValues** ppClientInfo, DWORD desiredAccess)
{
	if (!ppClientInfo)
		return E_POINTER;
	*ppClientInfo=NULL;
	IPortableDeviceValues* info=NULL;
	HRESULT hr=CoCreateInstance(CLSID_PortableDeviceValues, NULL, CLSCTX_INPROC_SERVER,
		IID_IPortableDeviceValues, (VOID**)&info);
	if (FAILED(hr))
		return hr;
	info->SetStringValue(WPD_CLIENT_NAME, PLUGIN_WPD_CLIENT_NAME);
	info->SetUnsignedIntegerValue(WPD_CLIENT_MAJOR_VERSION, PLUGIN_VERSION_MAJOR);
	info->SetUnsignedIntegerValue(WPD_CLIENT_MINOR_VERSION, PLUGIN_VERSION_MINOR);
	info->SetUnsignedIntegerValue(WPD_CLIENT_REVISION, PLUGIN_VERSION_REV);
	info->SetUnsignedIntegerValue(WPD_CLIENT_SECURITY_QUALITY_OF_SERVICE, SECURITY_IMPERSONATION);
	info->SetUnsignedIntegerValue(WPD_CLIENT_DESIRED_ACCESS, desiredAccess);
	info->SetUnsignedIntegerValue(WPD_CLIENT_SHARE_MODE, FILE_SHARE_READ | FILE_SHARE_WRITE);
	// Same cookie Explorer uses. Without it, WUDFHost rebuilds its MTP cache
	// inside IPortableDeviceContent::Delete and the call never finishes.
	info->SetStringValue(WPD_CLIENT_EVENT_COOKIE, L"{35786D3C-B075-49B9-88DD-029876E11C01}");
	*ppClientInfo=info;
	return S_OK;
}

static HRESULT OpenWpdDevice(LPCWSTR deviceId, IPortableDevice** ppDevice, DWORD devIndex=(DWORD)-1)
{
	if (!ppDevice)
		return E_POINTER;
	*ppDevice=NULL;
	if (!deviceId)
		return E_INVALIDARG;

	IPortableDeviceValues* client=NULL;
	HRESULT hr=CreateWpdClientInfo(&client, GENERIC_READ | GENERIC_WRITE);
	if (FAILED(hr))
		return hr;

	IPortableDevice* dev=NULL;
	hr=CoCreateInstance(CLSID_PortableDevice, NULL, CLSCTX_INPROC_SERVER, IID_IPortableDevice, (VOID**)&dev);
	if (SUCCEEDED(hr))
		hr=dev->Open(deviceId, client);

	if (SUCCEEDED(hr)) {
		if (StoredDeviceDiag && devIndex<StoredNumIds) {
			StoredDeviceDiag[devIndex].accessMode=1;
			StoredDeviceDiag[devIndex].lastOpenHr=S_OK;
		}
	} else {
		LogWpdError(L"Open(read-write)", hr);
		SAFE_RELEASE(dev);
		client->SetUnsignedIntegerValue(WPD_CLIENT_DESIRED_ACCESS, GENERIC_READ);
		HRESULT hr2=CoCreateInstance(CLSID_PortableDevice, NULL, CLSCTX_INPROC_SERVER, IID_IPortableDevice, (VOID**)&dev);
		if (SUCCEEDED(hr2)) {
			hr2=dev->Open(deviceId, client);
			if (SUCCEEDED(hr2)) {
				hr=hr2;
				if (StoredDeviceDiag && devIndex<StoredNumIds) {
					StoredDeviceDiag[devIndex].accessMode=2;
					StoredDeviceDiag[devIndex].lastOpenHr=hr2;
				}
			} else {
				LogWpdError(L"Open(read-only)", hr2);
				SAFE_RELEASE(dev);
				hr=hr2;
				if (StoredDeviceDiag && devIndex<StoredNumIds) {
					StoredDeviceDiag[devIndex].accessMode=0;
					StoredDeviceDiag[devIndex].lastOpenHr=hr2;
				}
			}
		} else {
			hr=hr2;
			if (StoredDeviceDiag && devIndex<StoredNumIds) {
				StoredDeviceDiag[devIndex].accessMode=0;
				StoredDeviceDiag[devIndex].lastOpenHr=hr2;
			}
		}
	}
	SAFE_RELEASE(client);
	*ppDevice=dev;
	return hr;
}

static void SanitizeFriendlyName(LPWSTR name)
{
	if (!name)
		return;
	for (WCHAR* p=name; *p; p++) {
		WCHAR ch=*p;
		if (ch==L'\\' || ch==L'/' || ch==L'*' || ch==L'?' ||
			ch==L'<' || ch==L'>' || ch==L':' || ch==L'"' || ch==L'|')
			*p=L'_';
	}
	wcutlastbackslash(name);
}

static void MakeFriendlyNameUnique(DWORD index)
{
	if (!StoredPnPFriendlyNames || !StoredPnPFriendlyNames[index])
		return;
	WCHAR base[256];
	wcslcpy(base, StoredPnPFriendlyNames[index], 256);
	int n=2;
	for (;;) {
		BOOL clash=FALSE;
		for (DWORD k=0; k<index; k++) {
			if (StoredPnPFriendlyNames[k] && wcscmp(StoredPnPFriendlyNames[index], StoredPnPFriendlyNames[k])==0) {
				clash=TRUE;
				break;
			}
		}
		if (!clash)
			break;
		WCHAR tmp[280];
		swprintf_s(tmp, L"%s (%d)", base, n++);
		CoTaskMemFree(StoredPnPFriendlyNames[index]);
		StoredPnPFriendlyNames[index]=wstrnew(tmp);
		if (!StoredPnPFriendlyNames[index])
			break;
	}
}

BOOL InitFunctionsIfNeeded(BOOL trueconnect)
{
	HRESULT hr;
	BOOL result=false;

	if (!firstinitialized) {
		HRESULT cohr=CoInitialize(NULL);
		firstinitialized=true;
		if (cohr==S_OK) {
			weInitializedCOM=TRUE;
			t_comOwnedByPlugin=TRUE;
			t_comInitedByUs=TRUE;
			t_comDepth++;
		} else if (cohr==S_FALSE) {
			weInitializedCOM=TRUE;
			t_comOwnedByPlugin=TRUE;
		}
	}
	if (!initialized) {
		initialized=true;
		hr = CoCreateInstance(CLSID_PortableDeviceManager, NULL, CLSCTX_INPROC_SERVER,
			IID_IPortableDeviceManager, (VOID**) &pDevMgr);
		if SUCCEEDED(hr) {
			result=true;
		} else {
			LogWpdError(L"CoCreateInstance(PortableDeviceManager)", hr);
			MessageBoxA(GetActiveWindow(),
				"Windows Portable Devices (WPD) is not available.\nThis plugin requires Windows Vista or later with WPD support.",
				PLUGIN_DISPLAY_NAME, MB_ICONSTOP);
			result=false;
		}
	} else
		result=true;
	AppleMdInit();
	if (result && pDevMgr && StoredNumIds==0)
		LoadAllDevices();
	/* result alone means the WPD manager exists, including zero devices.
	   Callers then resolve every path and log "Device not found!". */
	return (result && StoredNumIds>0) || AppleMdCount()>0;
}

// From: http://blogs.msdn.com/b/wpdblog/archive/2007/03/17/how-to-receive-wpd-device-arrival-events.aspx
#define WPD_DEVINTERFACE L"{6ac27878-a6fa-4155-ba85-f98f491d4f33}"
#define szWindowClass "PnpNotificationListener"
GUID guidDevInterface=GUID_NULL;

LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{  
	switch (uMsg) {
		case WM_CREATE:
		{
			DEV_BROADCAST_DEVICEINTERFACE db = {0};
			db.dbcc_size = sizeof(db);
			db.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
			CLSIDFromString(WPD_DEVINTERFACE, &guidDevInterface);
			db.dbcc_classguid  = guidDevInterface;
			hDevNotify = RegisterDeviceNotificationW(hWnd, &db, DEVICE_NOTIFY_WINDOW_HANDLE);
			return 1;
		}
		case WM_DEVICECHANGE:
			switch(wParam)
			{
				case DBT_DEVICEARRIVAL:
				case DBT_DEVICEREMOVECOMPLETE:
				{
					PDEV_BROADCAST_HDR pdbh = (PDEV_BROADCAST_HDR)lParam;
					if (pdbh != NULL && pdbh->dbch_devicetype == DBT_DEVTYP_DEVICEINTERFACE)
					{
						PDEV_BROADCAST_DEVICEINTERFACE pdbi = (PDEV_BROADCAST_DEVICEINTERFACE)lParam;
						if (IsEqualGUID(pdbi->dbcc_classguid, guidDevInterface)) 
						{
							DeviceEventReceived=true;
						}
					}
				 }
                 break;         
			} // switch (wParam)
			return 0;
		default:
			return DefWindowProc(hWnd, uMsg, wParam, lParam);
	} // switch (uMsg)
}

ATOM MyRegisterClass(HINSTANCE hInstance)
{
	WNDCLASS wc;
	memset(&wc,0,sizeof(wc));
	wc.style			= CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc	= (WNDPROC)WndProc;
	wc.hInstance		= hInstance;
	wc.lpszClassName	= szWindowClass;
	return RegisterClass(&wc);
}

BOOL RegisterForEventNotifications(void)
{
	if (!hWndNotify) {
		HINSTANCE hInstance=GetModuleHandle(NULL);
		MyRegisterClass(hInstance);
		hWndNotify=CreateWindow(szWindowClass, szWindowClass, WS_OVERLAPPEDWINDOW,
			CW_USEDEFAULT, 0, CW_USEDEFAULT, 0, NULL, NULL, hInstance, NULL);
	}
	return hWndNotify!=NULL;
}

void UnregisterNotification(void) {
	if (hDevNotify) {
		UnregisterDeviceNotification(hDevNotify);
		hDevNotify=NULL;
	}
	if (hWndNotify) {
		DestroyWindow(hWndNotify);
		hWndNotify=NULL;
	}
}

#define CACHESIZE 32
LPWSTR CachedDirs[CACHESIZE]={0};
DWORD CachedDirLens[CACHESIZE]={0};
LPWSTR CachedObjectIds[CACHESIZE]={0};
DWORD CachedLastUsedTimes[CACHESIZE]={0};

/* Full TC path -> MTP object id. A folder listing fills it, and a cold
   copy of one file reads the rest of that folder into it. Later files
   open by id. The 32-slot cache above only stores parent folders, so
   each file used to scan every sibling. Touched under LockPlugin. */
/* Power of two. 48000/131072 is about 37%, so linear probing stays short. */
#define OBJCACHE_CAP 131072
#define OBJCACHE_MAX 48000
#define WPD_READ_CHUNK (1024*1024)

typedef struct {
	LPWSTR path;
	LPWSTR id;
	DWORD hash;
	DWORD pathLen;
	BOOL tomb;
} ObjCacheSlot;

static ObjCacheSlot* g_objCache=NULL;
static DWORD g_objCacheCount=0;
static DWORD g_objTombs=0;
static DWORD g_wpdReadChunk=WPD_READ_CHUNK;
static int g_wpdReadFallbackLogged=0;
static void WpdTrace(const char* line);

static DWORD ObjCacheHash(const WCHAR* s, DWORD n)
{
	DWORD h=2166136261UL;
	for (DWORD i=0;i<n;i++) {
		h^=(DWORD)s[i];
		h*=16777619UL;
	}
	return h ? h : 1;
}

static BOOL ObjCacheNormalize(LPCWSTR path, WCHAR* dest, DWORD cch, DWORD* lenOut)
{
	DWORD n;
	if (!path || path[0]!='\\' || !dest || cch<3)
		return FALSE;
	wcslcpy(dest, path, cch-1);
	n=(DWORD)wcslen(dest);
	while (n>1 && dest[n-1]=='\\')
		dest[--n]=0;
	if (n<2)
		return FALSE;
	*lenOut=n;
	return TRUE;
}

static void ObjCacheFree(void)
{
	DWORD i;
	if (!g_objCache)
		return;
	for (i=0;i<OBJCACHE_CAP;i++) {
		CoTaskMemFree(g_objCache[i].path);
		CoTaskMemFree(g_objCache[i].id);
	}
	free(g_objCache);
	g_objCache=NULL;
	g_objCacheCount=0;
	g_objTombs=0;
}

static BOOL ObjCacheEnsure(void)
{
	if (g_objCache)
		return TRUE;
	g_objCache=(ObjCacheSlot*)malloc(sizeof(ObjCacheSlot)*OBJCACHE_CAP);
	if (!g_objCache)
		return FALSE;
	memset(g_objCache, 0, sizeof(ObjCacheSlot)*OBJCACHE_CAP);
	return TRUE;
}

static ObjCacheSlot* ObjCacheProbe(const WCHAR* key, DWORD len, DWORD hash, BOOL* found)
{
	DWORD mask=OBJCACHE_CAP-1;
	DWORD i=hash & mask;
	ObjCacheSlot* firstTomb=NULL;
	*found=FALSE;
	for (DWORD n=0;n<OBJCACHE_CAP;n++) {
		ObjCacheSlot* s=&g_objCache[i];
		if (!s->path && !s->tomb)
			return firstTomb ? firstTomb : s;
		if (!s->path && s->tomb) {
			if (!firstTomb)
				firstTomb=s;
		} else if (s->hash==hash && s->pathLen==len && wcscmp(s->path, key)==0) {
			*found=TRUE;
			return s;
		}
		i=(i+1)&mask;
	}
	return firstTomb;
}

static void ObjCacheRebuild(void);

static void ObjCachePut(LPCWSTR path, LPCWSTR objectId)
{
	WCHAR key[wdirtypemax];
	DWORD len=0, hash;
	BOOL found=FALSE;
	ObjCacheSlot* s;
	LPWSTR pcopy, icopy;
	if (!path || !objectId || !objectId[0])
		return;
	if (!ObjCacheNormalize(path, key, wdirtypemax, &len))
		return;
	if (!ObjCacheEnsure())
		return;
	if (g_objTombs>4096)
		ObjCacheRebuild();
	if (!g_objCache)
		return;
	hash=ObjCacheHash(key, len);
	s=ObjCacheProbe(key, len, hash, &found);
	if (!s)
		return;
	if (found) {
		/* A later sighting of the same path replaces the id, so a
		   recreated object is not stuck on the previous one. */
		if (s->id && wcscmp(s->id, objectId)==0)
			return;
		icopy=wstrnew((LPWSTR)objectId);
		if (!icopy)
			return;
		CoTaskMemFree(s->id);
		s->id=icopy;
		return;
	}
	if (g_objCacheCount>=OBJCACHE_MAX)
		return;
	pcopy=wstrnew((LPWSTR)key);
	icopy=wstrnew((LPWSTR)objectId);
	if (!pcopy || !icopy) {
		CoTaskMemFree(pcopy);
		CoTaskMemFree(icopy);
		return;
	}
	if (s->tomb && g_objTombs)
		g_objTombs--;
	s->path=pcopy;
	s->id=icopy;
	s->hash=hash;
	s->pathLen=len;
	s->tomb=FALSE;
	g_objCacheCount++;
}

static BOOL ObjCacheFind(LPCWSTR path, LPCWSTR* idOut)
{
	WCHAR key[wdirtypemax];
	DWORD len=0;
	BOOL found=FALSE;
	ObjCacheSlot* s;
	if (!idOut)
		return FALSE;
	*idOut=NULL;
	if (!g_objCache)
		return FALSE;
	if (!ObjCacheNormalize(path, key, wdirtypemax, &len))
		return FALSE;
	s=ObjCacheProbe(key, len, ObjCacheHash(key, len), &found);
	if (!found || !s || !s->id)
		return FALSE;
	*idOut=s->id;
	return TRUE;
}

static void ObjCacheRemoveExact(LPCWSTR path)
{
	WCHAR key[wdirtypemax];
	DWORD len=0;
	BOOL found=FALSE;
	ObjCacheSlot* s;
	if (!g_objCache)
		return;
	if (!ObjCacheNormalize(path, key, wdirtypemax, &len))
		return;
	s=ObjCacheProbe(key, len, ObjCacheHash(key, len), &found);
	if (!found || !s)
		return;
	CoTaskMemFree(s->path);
	CoTaskMemFree(s->id);
	s->path=NULL;
	s->id=NULL;
	s->hash=0;
	s->pathLen=0;
	s->tomb=TRUE;
	if (g_objCacheCount)
		g_objCacheCount--;
	g_objTombs++;
}

static void ObjCacheForget(LPCWSTR path)
{
	/* Always LockPlugin. t_pluginLockHeld counts Lock/Unlock pairs, and
	   ProgressCheck / PrefetchBatchValues drop g_cs without changing it,
	   so the counter is not ownership on reentry. The section is recursive. */
	LockPlugin();
	ObjCacheRemoveExact(path);
	UnlockPlugin();
}

static void ObjCacheRemovePrefix(LPCWSTR prefix)
{
	WCHAR key[wdirtypemax];
	WCHAR child[wdirtypemax];
	DWORD exactLen, childLen, i;
	if (!g_objCache || !prefix || !prefix[0])
		return;
	if (prefix[0]=='\\')
		wcslcpy(key, prefix, wdirtypemax-1);
	else {
		key[0]='\\';
		key[1]=0;
		wcslcat(key, prefix, wdirtypemax-1);
	}
	exactLen=(DWORD)wcslen(key);
	while (exactLen>1 && key[exactLen-1]=='\\')
		key[--exactLen]=0;
	if (exactLen+2>=wdirtypemax)
		return;
	wcslcpy(child, key, wdirtypemax-1);
	child[exactLen]='\\';
	child[exactLen+1]=0;
	childLen=exactLen+1;
	for (i=0;i<OBJCACHE_CAP;i++) {
		ObjCacheSlot* s=&g_objCache[i];
		if (!s->path)
			continue;
		if ((s->pathLen==exactLen && wcscmp(s->path, key)==0) ||
			(s->pathLen>=childLen && wcsncmp(s->path, child, childLen)==0)) {
			CoTaskMemFree(s->path);
			CoTaskMemFree(s->id);
			s->path=NULL;
			s->id=NULL;
			s->hash=0;
			s->pathLen=0;
			s->tomb=TRUE;
			if (g_objCacheCount)
				g_objCacheCount--;
			g_objTombs++;
		}
	}
	if (g_objTombs>4096)
		ObjCacheRebuild();
}

static void ObjCacheRebuild(void)
{
	ObjCacheSlot* old;
	DWORD i;
	if (!g_objCache)
		return;
	old=g_objCache;
	g_objCache=NULL;
	g_objCacheCount=0;
	g_objTombs=0;
	if (!ObjCacheEnsure()) {
		for (i=0;i<OBJCACHE_CAP;i++) {
			CoTaskMemFree(old[i].path);
			CoTaskMemFree(old[i].id);
		}
		free(old);
		return;
	}
	for (i=0;i<OBJCACHE_CAP;i++) {
		if (old[i].path && old[i].id)
			ObjCachePut(old[i].path, old[i].id);
		CoTaskMemFree(old[i].path);
		CoTaskMemFree(old[i].id);
	}
	free(old);
}

static int g_objCacheLongLogged=0;

static void ObjCachePathTooLong(void)
{
	if (g_objCacheLongLogged)
		return;
	g_objCacheLongLogged=1;
	WpdTrace("objcache path too long");
}

static void RememberWalkChild(LPCWSTR device, LPCWSTR relStart, LPCWSTR relCur, LPCWSTR childName, LPCWSTR objectId)
{
	WCHAR full[wdirtypemax];
	size_t cur, n;
	if (!device || !device[0] || !childName || !childName[0] || !objectId || !objectId[0])
		return;
	if (wcslen(device)+wcslen(childName)+2>=wdirtypemax) {
		ObjCachePathTooLong();
		return;
	}
	full[0]='\\';
	full[1]=0;
	wcslcat(full, device, wdirtypemax-1);
	wcslcatbackslash(full, wdirtypemax-1);
	if (relStart && relCur && relCur>relStart) {
		n=(size_t)(relCur-relStart);
		cur=wcslen(full);
		if (cur+n+wcslen(childName)+2>=wdirtypemax) {
			ObjCachePathTooLong();
			return;
		}
		wmemcpy(full+cur, relStart, n);
		full[cur+n]=0;
		if (n>0 && full[cur+n-1]!='\\')
			wcslcatbackslash(full, wdirtypemax-1);
	}
	wcslcat(full, childName, wdirtypemax-1);
	ObjCachePut(full, objectId);
}

static void RememberListedObject(pLastFindStuct lf, WIN32_FIND_DATAW* fd, LPCWSTR objectId)
{
	WCHAR full[wdirtypemax];
	if (!lf || !fd || !objectId || !objectId[0] || !fd->cFileName[0])
		return;
	wcslcpy(full, lf->Path, wdirtypemax-1);
	if (!full[0])
		return;
	if (full[wcslen(full)-1]!='\\')
		wcslcatbackslash(full, wdirtypemax-1);
	if (wcslen(full)+wcslen(fd->cFileName)>=wdirtypemax-1) {
		ObjCachePathTooLong();
		return;
	}
	wcslcat(full, fd->cFileName, wdirtypemax-1);
	ObjCachePut(full, objectId);
}

void ClearCache() {
	for (int i=0;i<CACHESIZE;i++) {
		if (CachedDirs[i]!=NULL)
			CoTaskMemFree(CachedDirs[i]);
		if (CachedObjectIds[i]!=NULL)
			CoTaskMemFree(CachedObjectIds[i]);
	}
	memset(&CachedDirs,0,sizeof(CachedDirs));
	memset(&CachedDirLens,0,sizeof(CachedDirLens));
	memset(&CachedObjectIds,0,sizeof(CachedObjectIds));
	memset(&CachedLastUsedTimes,0,sizeof(CachedLastUsedTimes));
	ObjCacheFree();
	/* A bad phone shrinks the read size for the process. The next device
	   should try 1 MB again. */
	g_wpdReadChunk=WPD_READ_CHUNK;
	g_wpdReadFallbackLogged=0;
}

void RemoveNameFromCache(LPWSTR pdir) {
	WCHAR fulldir[1024];
	wcslcpy(fulldir,pdir,1022);
	wcslcatbackslash(fulldir,1023);
	DWORD len=(DWORD)wcslen(fulldir);
	if (len<=1)
		return;
	// look whether the dir or any subdir in it is already in the cache
	for (int i=0;i<CACHESIZE;i++) {
		if (CachedDirLens[i]>=len && wcsncmp(fulldir,CachedDirs[i],len)==0) {
			CoTaskMemFree(CachedDirs[i]);
			CachedDirs[i]=NULL;
			CoTaskMemFree(CachedObjectIds[i]);
			CachedObjectIds[i]=NULL;
			CachedDirLens[i]=0;
			CachedLastUsedTimes[i]=0;
		}
	}
	ObjCacheRemovePrefix(fulldir);
}

void RemoveFullPathFromCache(LPWSTR pdir) {
	if (!pdir || wcslen(pdir)<2)
		return;
	if (pdir[0]=='\\')
		RemoveNameFromCache(pdir+1);
	else
		RemoveNameFromCache(pdir);
}

void AddNameToCache(LPWSTR deviceName,LPWSTR pdir,LPWSTR pObjectId,DWORD time) {
	WCHAR fulldir[1024];
	if (!deviceName || !deviceName[0])
		return;
	wcslcpy(fulldir,deviceName,1022);
	wcslcatbackslash(fulldir,1023);
	if (pdir && pdir[0])
		wcslcat(fulldir,pdir,1022);
	wcslcatbackslash(fulldir,1023);
	DWORD len=(DWORD)wcslen(fulldir);
	if (len<=1)
		return;
	// first, look whether the dir is already in the cache
	for (int i=0;i<CACHESIZE;i++) {
		if (CachedDirLens[i]==len && wcscmp(fulldir,CachedDirs[i])==0)
			return;
	}
	// second, look for a free space
	int lastmatch=-1;
	for (int i=0;i<CACHESIZE;i++) {
		if (CachedDirs[i]==0) {
			lastmatch=i;
			break;
		}
	}
	// third, look for the one with the oldest timestamp
	if (lastmatch<0) {
		DWORD oldesttime=0xFFFFFFFF;
		for (int i=0;i<CACHESIZE;i++) {
			if (CachedLastUsedTimes[i]<oldesttime) {
				oldesttime=CachedLastUsedTimes[i];
				lastmatch=i;
			}
		}
		if (lastmatch>=0) {
			CoTaskMemFree(CachedDirs[lastmatch]);
			CoTaskMemFree(CachedObjectIds[lastmatch]);
		}
	}
	CachedDirs[lastmatch]=wstrnew(fulldir);
	CachedDirLens[lastmatch]=len;
	CachedObjectIds[lastmatch]=wstrnew(pObjectId);
	CachedLastUsedTimes[lastmatch]=time;
}

BOOL FindNameInCache(LPWSTR deviceName,LPWSTR pdir,LPWSTR* returnedObjectId,LPWSTR* pdirsubstart) {
	WCHAR fulldir[1024];
	if (!deviceName || !deviceName[0])
		return false;
	wcslcpy(fulldir,deviceName,1022);
	wcslcatbackslash(fulldir,1023);
	DWORD devicePartLen=(DWORD)wcslen(fulldir);
	if (pdir && pdir[0])
		wcslcat(fulldir,pdir,1022);
	wcslcatbackslash(fulldir,1023);
	DWORD maxmatchlen=0;
	int lastmatch=-1;
	// find longest match!
	for (int i=0;i<CACHESIZE;i++) {
		if (CachedDirs[i]) {
			if (CachedDirLens[i]>maxmatchlen) {
				if (wcsncmp(CachedDirs[i],fulldir,CachedDirLens[i])==0) {
					lastmatch=i;
					maxmatchlen=CachedDirLens[i];
				}
			}
		}
	}
	if (lastmatch>=0) {
		DWORD matchedSubLen=(maxmatchlen>devicePartLen) ? (maxmatchlen-devicePartLen) : 0;
		if (pdir && wcslen(pdir)>matchedSubLen)
			*pdirsubstart=pdir+matchedSubLen;
		else if (pdir)
			*pdirsubstart=pdir+wcslen(pdir);  // full match
		else
			*pdirsubstart=pdir;
		*returnedObjectId=CachedObjectIds[lastmatch];
		return true;
	}
	return false;
}

static void PickObjectDisplayName(IPortableDeviceValues* v, WCHAR* out, DWORD cch);

HRESULT GetFolderIDFromPathName(LPWSTR pPath,IEnumPortableDeviceObjectIDs** pEnumObjectIDsRetVal,
	IPortableDeviceProperties** pPropertiesRetVal,IPortableDeviceContent** pDeviceContent,LPWSTR* pStorageIDRetVal)
{
	if (StoredPnPFriendlyNames==NULL || StoredPnpDeviceIDs==NULL)
		return E_FAIL;
	// wsSearch has form \Devicename\path1\path2
	// First, get Device

	IPortableDevice* pDevice=NULL;
	IPortableDeviceContent* pContent=NULL;
	IEnumPortableDeviceObjectIDs* pEnumObjectIDs=NULL;
	IPortableDeviceProperties* pProperties=NULL;
	IPortableDeviceKeyCollection* pPropertiesToRead=NULL;
	WCHAR *pname,*pnext,*pdirstart,*pdirsubstart;
	HRESULT hr;
	WCHAR wcSearch[1024];

	wcslcpy(wcSearch,pPath+1,1023);
	pdirstart=wcschr(wcSearch,'\\');
	if (pdirstart) {
		pdirstart[0]=0;
		pdirstart++;
	} else {
		pdirstart=wcSearch+wcslen(wcSearch);  // "\Device" with no trailing slash
	}
	if (wcSearch[0]==0)
		return E_FAIL;
	// Find the right device, p points to it!

	WCHAR* DeviceID=NULL;
	DWORD DeviceIndex=0;
	for (DeviceIndex=0;DeviceIndex<StoredNumIds;DeviceIndex++) {
		if (wcscmp((const wchar_t *)StoredPnPFriendlyNames[DeviceIndex],wcSearch)==0) {
			DeviceID=StoredPnpDeviceIDs[DeviceIndex];
			pDevice=StoredDevices[DeviceIndex];
			break;
		}
	}
	if (DeviceID==NULL) {
		LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,"Device not found!");
		return E_FAIL;
	}
	if (pDevice==NULL) {
		hr = OpenWpdDevice(DeviceID, &pDevice, DeviceIndex);
		if (SUCCEEDED(hr))
			StoredDevices[DeviceIndex]=pDevice;
		else
			return hr;
	} else
		hr=S_OK;
	if (SUCCEEDED(hr)) {
		hr = pDevice->Content(&pContent);
		if (FAILED(hr)) {
			LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,"No content on Device!");
			return hr;
		} 
	}
	if (SUCCEEDED(hr) && pContent) {
		LPCWSTR cachedId=NULL;
		if (ObjCacheFind(pPath, &cachedId) && cachedId) {
			BOOL use=TRUE;
			IEnumPortableDeviceObjectIDs* en=NULL;
			if (pEnumObjectIDsRetVal) {
				HRESULT hrEn=pContent->EnumObjects(0, (LPWSTR)cachedId, NULL, &en);
				if (FAILED(hrEn)) {
					ObjCacheRemoveExact(pPath);
					SAFE_RELEASE(en);
					use=FALSE;
				}
			}
			if (use) {
				if (pEnumObjectIDsRetVal)
					*pEnumObjectIDsRetVal=en;
				if (pPropertiesRetVal)
					pContent->Properties(pPropertiesRetVal);
				if (pDeviceContent)
					*pDeviceContent=pContent;
				else
					SAFE_RELEASE(pContent);
				if (pStorageIDRetVal)
					*pStorageIDRetVal=wstrnew((LPWSTR)cachedId);
				return S_OK;
			}
		}
	}
	PWSTR returnedObjectId=NULL;
	pdirsubstart=pdirstart;
	if (!FindNameInCache(wcSearch,pdirstart,&returnedObjectId,&pdirsubstart))
		returnedObjectId=WPD_DEVICE_OBJECT_ID;

	if (pdirsubstart[0]==NULL) { // device root
		if (pEnumObjectIDsRetVal) {
			hr = pContent->EnumObjects(0,               // Flags are unused
                     returnedObjectId,     // Starting from the passed in object
                     NULL,            // Filter is unused
                     &pEnumObjectIDs);
			*pEnumObjectIDsRetVal=pEnumObjectIDs;
		} else 
			hr=S_OK;
		if (pPropertiesRetVal)
			pContent->Properties(pPropertiesRetVal);
		if (pDeviceContent)
			*pDeviceContent=pContent;
		else
			SAFE_RELEASE(pContent);
		if (pStorageIDRetVal)
			*pStorageIDRetVal=wstrnew(returnedObjectId);
		return hr;
	}

	// ShowSupportedFormats(pIDevice);
	if (SUCCEEDED(hr))
		hr = pContent->Properties(&pProperties);
	if (SUCCEEDED(hr))
		hr = CoCreateInstance(CLSID_PortableDeviceKeyCollection,
                      NULL,
                      CLSCTX_INPROC_SERVER,
					  IID_IPortableDeviceKeyCollection,
                      (VOID**) &pPropertiesToRead);
	if (SUCCEEDED(hr)) {
		pPropertiesToRead->Add(WPD_OBJECT_NAME);
		pPropertiesToRead->Add(WPD_OBJECT_ORIGINAL_FILE_NAME);
		pPropertiesToRead->Add(WPD_STORAGE_DESCRIPTION);
		pPropertiesToRead->Add(WPD_FUNCTIONAL_OBJECT_CATEGORY);
	}
	LPWSTR LastParentName=wstrnew(WPD_DEVICE_OBJECT_ID);
	if (SUCCEEDED(hr))
		hr = pContent->EnumObjects(0,               // Flags are unused
                                  returnedObjectId,     // Starting from the passed in object
                                  NULL,            // Filter is unused
                                  &pEnumObjectIDs);
	if (FAILED(hr)) {
		SAFE_RELEASE(pPropertiesToRead);
		SAFE_RELEASE(pProperties);
		SAFE_RELEASE(pEnumObjectIDs);
		SAFE_RELEASE(pContent);
		return hr;
	}
	pname=pdirsubstart;
	pnext=wcschr(pname,'\\');
	if (pnext)
		pnext[0]=0;

	DWORD cFetched=0;
	DWORD time=GetTickCount();
	LPWSTR foundId=NULL;
	BOOL stopDrain=FALSE;
	/* FsGetFile asks only for the object id. The first miss reads every
	   sibling into the cache, so the rest of a large copy does not scan
	   the folder again. Once the cache is full, stop at the match. */
	BOOL idOnly=(pEnumObjectIDsRetVal==NULL && pPropertiesRetVal==NULL && pStorageIDRetVal!=NULL);
	while (SUCCEEDED(hr)) {
		PWSTR szObjectIDArray[NUM_OBJECTS_TO_REQUEST];
		hr = pEnumObjectIDs->Next(NUM_OBJECTS_TO_REQUEST,   // Number of objects to request on each NEXT call
			                          szObjectIDArray,          // Array of PWSTR array which will be populated on each NEXT call
				                      &cFetched);               // Number of objects written to the PWSTR array
		DWORD i=0;
		if (cFetched==0)
			hr=E_FAIL;
		while (SUCCEEDED(hr) && i<cFetched) {
			IPortableDeviceValues* pObjectProperties=NULL;
			HRESULT hr2=pProperties->GetValues(szObjectIDArray[i],
                                pPropertiesToRead,   // The properties we want to read
                                &pObjectProperties); // Driver supplied property values for the specified object
			if (SUCCEEDED(hr2) && pObjectProperties) {
				WCHAR showname[MAX_PATH];
				PickObjectDisplayName(pObjectProperties, showname, MAX_PATH);
				SAFE_RELEASE(pObjectProperties);

				RememberWalkChild(wcSearch, pdirstart, pname, showname, szObjectIDArray[i]);
				if (wcscmp(showname,pname)==0) {  //found!!
					if (idOnly && !pnext) {
						if (!foundId)
							foundId=wstrnew(szObjectIDArray[i]);
						if (foundId && g_objCacheCount>=OBJCACHE_MAX)
							stopDrain=TRUE;
					} else {
					AddNameToCache(wcSearch,pdirstart,szObjectIDArray[i],time);
					SAFE_RELEASE(pEnumObjectIDs);

					CoTaskMemFree(LastParentName);
					LastParentName=wstrnew(szObjectIDArray[i]);
					for (i=0;i<cFetched;i++)
						CoTaskMemFree(szObjectIDArray[i]);
					cFetched=0;

					pname=pnext;
					if (pname) {
						pname[0]='\\';
						pname++;
						pnext=wcschr(pname,'\\');
						if (pnext)
							pnext[0]=0;
						if (pname[0]==0)
							pname=NULL;
					}
					if (pname || pEnumObjectIDsRetVal) {
						hr = pContent->EnumObjects(0,               // Flags are unused
									  LastParentName,               // Subitem
									  NULL,                         // Filter is unused
									  &pEnumObjectIDs);
						if (!SUCCEEDED(hr))    // a file?
							pEnumObjectIDs=NULL;
					}
					if (!pname) {   //we are done!
						if (pEnumObjectIDsRetVal)
							*pEnumObjectIDsRetVal=pEnumObjectIDs;
						if (pPropertiesRetVal)
							*pPropertiesRetVal=pProperties;
						else
							SAFE_RELEASE(pProperties);
						if (pDeviceContent)
							*pDeviceContent=pContent;
						else
							SAFE_RELEASE(pContent);
						if (pStorageIDRetVal)
							*pStorageIDRetVal=LastParentName;
						else
							CoTaskMemFree(LastParentName);
						SAFE_RELEASE(pPropertiesToRead);
						return S_OK;
					}
					}
				}
			}
			if (stopDrain)
				break;
			i++;
		}
		for (i=0;i<cFetched;i++)
			CoTaskMemFree(szObjectIDArray[i]);
		if (stopDrain)
			break;
	}
	if (foundId) {
		SAFE_RELEASE(pPropertiesToRead);
		SAFE_RELEASE(pProperties);
		SAFE_RELEASE(pEnumObjectIDs);
		if (pDeviceContent)
			*pDeviceContent=pContent;
		else
			SAFE_RELEASE(pContent);
		/* This scan stored the last duplicate name. Keep the id we return. */
		ObjCachePut(pPath, foundId);
		*pStorageIDRetVal=foundId;
		if (LastParentName)
			CoTaskMemFree(LastParentName);
		return S_OK;
	}
	SAFE_RELEASE(pPropertiesToRead);
	SAFE_RELEASE(pProperties);
	SAFE_RELEASE(pEnumObjectIDs);
	SAFE_RELEASE(pContent);
	if (LastParentName)
		CoTaskMemFree(LastParentName);
	return E_FAIL;
}

static BOOL NameContainsI(LPCWSTR hay, LPCWSTR needle)
{
	if (!hay || !needle || !needle[0])
		return FALSE;
	size_t n=wcslen(needle);
	for (LPCWSTR p=hay; *p; p++) {
		if (_wcsnicmp(p, needle, n)==0)
			return TRUE;
	}
	return FALSE;
}

static BOOL IsGenericWpdName(LPCWSTR name)
{
	if (!name || !name[0])
		return TRUE;
	WCHAR buf[256];
	wcslcpy(buf, name, 256);
	WCHAR* s=buf;
	while (*s==L' ' || *s==L'\t')
		s++;
	WCHAR* e=s+wcslen(s);
	while (e>s && (e[-1]==L' ' || e[-1]==L'\t'))
		*--e=0;
	if (!s[0])
		return TRUE;
	if (_wcsicmp(s, L"USB")==0 || _wcsicmp(s, L"MTP")==0 ||
		_wcsicmp(s, L"Android")==0 || _wcsicmp(s, L"Generic")==0 ||
		_wcsicmp(s, L"Unknown")==0 || _wcsicmp(s, L"Device")==0)
		return TRUE;
	if (_wcsnicmp(s, L"USB", 3)==0) {
		LPCWSTR p=s+3;
		while (*p==L' ' || *p==L'-' || *p==L'_' || *p==L'#')
			p++;
		if (!p[0])
			return TRUE;
		BOOL digits=TRUE;
		for (LPCWSTR q=p; *q; q++) {
			if (*q<L'0' || *q>L'9') {
				digits=FALSE;
				break;
			}
		}
		if (digits)
			return TRUE;
	}
	if (_wcsnicmp(s, L"Device", 6)==0) {
		LPCWSTR p=s+6;
		while (*p==L' ' || *p==L'-' || *p==L'_' || *p==L'#')
			p++;
		if (!p[0])
			return TRUE;
		BOOL digits=TRUE;
		for (LPCWSTR q=p; *q; q++) {
			if (*q<L'0' || *q>L'9') {
				digits=FALSE;
				break;
			}
		}
		if (digits)
			return TRUE;
	}
	static const WCHAR* gen[]={
		L"MTP Device", L"MTP USB", L"USB MTP",
		L"Portable Device", L"Portable Devices",
		L"Android Phone", L"Android Device", L"Android Composite",
		L"USB Composite", L"Composite Device",
		L"Unknown Device", L"Generic Device",
		L"ADB Interface", L"ADB Composite",
		L"MTP-устройств", L"MTP устройств", L"устройство MTP", L"устройств MTP",
		L"стандартное MTP", L"USB-устройств", L"USB устройств",
		L"портативное устройств"
	};
	for (int i=0;i<(int)(sizeof(gen)/sizeof(gen[0]));i++) {
		if (NameContainsI(s, gen[i]))
			return TRUE;
	}
	if (NameContainsI(s, L"MTP") &&
		(NameContainsI(s, L"USB") || NameContainsI(s, L"Device") ||
		 NameContainsI(s, L"устройств") || NameContainsI(s, L"стандарт")))
		return TRUE;
	if (NameContainsI(s, L"USB") && NameContainsI(s, L"устройств"))
		return TRUE;
	return FALSE;
}

static BOOL QueryWpdMgrString(IPortableDeviceManager* mgr, LPCWSTR pnpId, int kind, WCHAR* out, DWORD cch)
{
	if (out && cch)
		out[0]=0;
	if (!mgr || !pnpId || !out || cch<2)
		return FALSE;
	WCHAR tmp[256];
	tmp[0]=0;
	DWORD n=0;
	HRESULT hr=E_FAIL;
	if (kind==0)
		hr=mgr->GetDeviceFriendlyName((LPWSTR)pnpId, NULL, &n);
	else if (kind==1)
		hr=mgr->GetDeviceDescription((LPWSTR)pnpId, NULL, &n);
	else
		hr=mgr->GetDeviceManufacturer((LPWSTR)pnpId, NULL, &n);
	if (SUCCEEDED(hr) && n>1 && n<=256) {
		if (kind==0)
			hr=mgr->GetDeviceFriendlyName((LPWSTR)pnpId, tmp, &n);
		else if (kind==1)
			hr=mgr->GetDeviceDescription((LPWSTR)pnpId, tmp, &n);
		else
			hr=mgr->GetDeviceManufacturer((LPWSTR)pnpId, tmp, &n);
	} else {
		n=256;
		if (kind==0)
			hr=mgr->GetDeviceFriendlyName((LPWSTR)pnpId, tmp, &n);
		else if (kind==1)
			hr=mgr->GetDeviceDescription((LPWSTR)pnpId, tmp, &n);
		else
			hr=mgr->GetDeviceManufacturer((LPWSTR)pnpId, tmp, &n);
	}
	if (FAILED(hr) || tmp[0]==0)
		return FALSE;
	SanitizeFriendlyName(tmp);
	WCHAR* s=tmp;
	while (*s==L' ' || *s==L'\t')
		s++;
	WCHAR* e=s+wcslen(s);
	while (e>s && (e[-1]==L' ' || e[-1]==L'\t'))
		*--e=0;
	if (!s[0])
		return FALSE;
	wcslcpy(out, s, cch);
	return TRUE;
}

static void ComposeWpdDisplayName(WCHAR* out, DWORD cch, LPCWSTR model, LPCWSTR mfr, LPCWSTR friendly)
{
	if (!out || cch<2)
		return;
	out[0]=0;
	WCHAR pick[256]=L"";
	if (!IsGenericWpdName(model))
		wcslcpy(pick, model, 256);
	else if (!IsGenericWpdName(friendly))
		wcslcpy(pick, friendly, 256);
	if (pick[0]) {
		if (!IsGenericWpdName(mfr) && mfr && wcslen(mfr)>=2 && !NameContainsI(pick, mfr))
			swprintf_s(out, cch, L"%s %s", mfr, pick);
		else
			wcslcpy(out, pick, cch);
		return;
	}
	if (!IsGenericWpdName(mfr))
		wcslcpy(out, mfr, cch);
}

static BOOL CopyWpdPropString(IPortableDeviceValues* v, REFPROPERTYKEY key, WCHAR* dest, DWORD cch)
{
	if (!dest || !cch)
		return FALSE;
	dest[0]=0;
	if (!v)
		return FALSE;
	LPWSTR s=NULL;
	if (SUCCEEDED(v->GetStringValue(key, &s)) && s && s[0]) {
		wcslcpy(dest, s, cch);
		SanitizeFriendlyName(dest);
	}
	if (s)
		CoTaskMemFree(s);
	return dest[0]!=0;
}

// Same properties as Alt+Enter / quote info (WPD_DEVICE_MODEL), not PnP USB1.
static BOOL QueryOpenedDeviceIdentity(IPortableDevice* dev, WCHAR* model, DWORD mcch, WCHAR* mfr, DWORD frcch, WCHAR* friendly, DWORD fcch)
{
	if (model && mcch)
		model[0]=0;
	if (mfr && frcch)
		mfr[0]=0;
	if (friendly && fcch)
		friendly[0]=0;
	if (!dev)
		return FALSE;
	IPortableDeviceContent* content=NULL;
	if (FAILED(dev->Content(&content)) || !content)
		return FALSE;
	IPortableDeviceProperties* props=NULL;
	HRESULT hr=content->Properties(&props);
	SAFE_RELEASE(content);
	if (FAILED(hr) || !props)
		return FALSE;
	IPortableDeviceKeyCollection* keys=NULL;
	hr=CoCreateInstance(CLSID_PortableDeviceKeyCollection, NULL, CLSCTX_INPROC_SERVER,
		IID_IPortableDeviceKeyCollection, (void**)&keys);
	if (FAILED(hr) || !keys) {
		SAFE_RELEASE(props);
		return FALSE;
	}
	keys->Add(WPD_DEVICE_MODEL);
	keys->Add(WPD_DEVICE_MANUFACTURER);
	keys->Add(WPD_DEVICE_FRIENDLY_NAME);
	IPortableDeviceValues* v=NULL;
	hr=props->GetValues(WPD_DEVICE_OBJECT_ID, keys, &v);
	SAFE_RELEASE(keys);
	SAFE_RELEASE(props);
	if (FAILED(hr) || !v)
		return FALSE;
	if (model && mcch)
		CopyWpdPropString(v, WPD_DEVICE_MODEL, model, mcch);
	if (mfr && frcch)
		CopyWpdPropString(v, WPD_DEVICE_MANUFACTURER, mfr, frcch);
	if (friendly && fcch)
		CopyWpdPropString(v, WPD_DEVICE_FRIENDLY_NAME, friendly, fcch);
	SAFE_RELEASE(v);
	return (model && model[0]) || (mfr && mfr[0]) || (friendly && friendly[0]);
}

static void PickObjectDisplayName(IPortableDeviceValues* v, WCHAR* out, DWORD cch)
{
	if (!out || cch<2)
		return;
	out[0]=0;
	if (!v) {
		wcslcpy(out, L"_", cch);
		return;
	}
	WCHAR orig[MAX_PATH]=L"", name[MAX_PATH]=L"", stor[MAX_PATH]=L"";
	CopyWpdPropString(v, WPD_OBJECT_ORIGINAL_FILE_NAME, orig, MAX_PATH);
	CopyWpdPropString(v, WPD_OBJECT_NAME, name, MAX_PATH);
	CopyWpdPropString(v, WPD_STORAGE_DESCRIPTION, stor, MAX_PATH);
	GUID cat=GUID_NULL;
	v->GetGuidValue(WPD_FUNCTIONAL_OBJECT_CATEGORY, &cat);
	BOOL isStor=IsEqualGUID(cat, WPD_FUNCTIONAL_CATEGORY_STORAGE);
	LPCWSTR pick=NULL;
	if (stor[0] && (isStor || IsGenericWpdName(orig) || IsGenericWpdName(name) || !orig[0]))
		pick=stor;
	else if (orig[0] && !IsGenericWpdName(orig))
		pick=orig;
	else if (name[0] && !IsGenericWpdName(name))
		pick=name;
	else if (stor[0])
		pick=stor;
	else if (orig[0])
		pick=orig;
	else if (name[0])
		pick=name;
	if (pick && pick[0] && wcscmp(pick, L"\\")!=0)
		wcslcpy(out, pick, cch);
	else
		wcslcpy(out, L"_", cch);
}

static void PickWpdDisplayName(IPortableDeviceManager* mgr, LPCWSTR pnpId, DWORD index, WCHAR* out, DWORD cch)
{
	if (!out || cch<2)
		return;
	out[0]=0;
	WCHAR friendly[256]=L"", desc[256]=L"", mfr[256]=L"";
	QueryWpdMgrString(mgr, pnpId, 0, friendly, 256);
	QueryWpdMgrString(mgr, pnpId, 1, desc, 256);
	QueryWpdMgrString(mgr, pnpId, 2, mfr, 256);
	ComposeWpdDisplayName(out, cch, desc, mfr, friendly);
	if (out[0] && !IsGenericWpdName(out))
		return;
	if (pnpId && NameContainsI(pnpId, L"usb"))
		swprintf_s(out, cch, L"USB%d", index+1);
	else
		swprintf_s(out, cch, L"Device%d", index+1);
}

static void RefineNamesFromWpdModel(void)
{
	for (DWORD i=0;i<StoredNumIds;i++) {
		IPortableDevice* dev=StoredDevices[i];
		if (!dev) {
			if (FAILED(OpenWpdDevice(StoredPnpDeviceIDs[i], &dev, i)) || !dev)
				continue;
			StoredDevices[i]=dev;
		}
		WCHAR model[256]=L"", mfr[256]=L"", friendly[256]=L"", showname[256]=L"";
		if (!QueryOpenedDeviceIdentity(dev, model, 256, mfr, 256, friendly, 256))
			continue;
		ComposeWpdDisplayName(showname, 256, model, mfr, friendly);
		if (!showname[0] || IsGenericWpdName(showname))
			continue;
		SanitizeFriendlyName(showname);
		if (StoredPnPFriendlyNames[i] && wcscmp(StoredPnPFriendlyNames[i], showname)==0)
			continue;
		CoTaskMemFree(StoredPnPFriendlyNames[i]);
		StoredPnPFriendlyNames[i]=wstrnew(showname);
		if (!StoredPnPFriendlyNames[i]) {
			StoredPnPFriendlyNames[i]=(PWSTR)CoTaskMemRealloc(NULL,16*sizeof(WCHAR));
			if (StoredPnPFriendlyNames[i])
				swprintf_s(StoredPnPFriendlyNames[i],16,L"Device%d",i+1);
		}
	}
	for (DWORD i=0;i<StoredNumIds;i++)
		MakeFriendlyNameUnique(i);
}

BOOL LoadAllDevices()
{
	RegisterForEventNotifications();
	StoredNumIds=0;
	HRESULT hr = pDevMgr->GetDevices(NULL,&StoredNumIds);
	if (FAILED(hr)) {
		LogWpdError(L"GetDevices", hr);
		return false;
	}
	if (StoredNumIds) {
		StoredPnpDeviceIDs = (PWSTR*)malloc(StoredNumIds*sizeof(LPWSTR));
		StoredPnPFriendlyNames = (PWSTR*)malloc(StoredNumIds*sizeof(LPWSTR));
		int sz=StoredNumIds*sizeof(IPortableDevice*);
		StoredDevices = (IPortableDevice**)malloc(sz);
		StoredEventCookies = (LPWSTR*)malloc(StoredNumIds*sizeof(LPWSTR));
		StoredDeviceBusy = (LONG*)malloc(StoredNumIds*sizeof(LONG));
		StoredDeviceDiag = (WpdDeviceDiag*)calloc(StoredNumIds, sizeof(WpdDeviceDiag));
		if (!StoredPnpDeviceIDs || !StoredPnPFriendlyNames || !StoredDevices || !StoredEventCookies || !StoredDeviceBusy || !StoredDeviceDiag) {
			FreeDeviceList();
			return false;
		}
		memset(StoredPnpDeviceIDs,0,StoredNumIds*sizeof(LPWSTR));
		memset(StoredPnPFriendlyNames,0,StoredNumIds*sizeof(LPWSTR));
		memset(StoredDevices,0,sz);
		memset(StoredEventCookies,0,StoredNumIds*sizeof(LPWSTR));
		memset(StoredDeviceBusy,0,StoredNumIds*sizeof(LONG));
		for (DWORD i=0;i<StoredNumIds;i++)
			StoredDeviceDiag[i].accessMode=-1;
		hr = pDevMgr->GetDevices(StoredPnpDeviceIDs, &StoredNumIds);
		if (FAILED(hr)) {
			LogWpdError(L"GetDevices(list)", hr);
			FreeDeviceList();
			return false;
		}
		LogProc(PluginNumber,MSGTYPE_CONNECT,"CONNECT \\");
		connected=true;

		for (DWORD i=0;i<StoredNumIds;i++) {
			WCHAR showname[256];
			PickWpdDisplayName(pDevMgr, StoredPnpDeviceIDs[i], i, showname, 256);
			SanitizeFriendlyName(showname);
			StoredPnPFriendlyNames[i]=wstrnew(showname);
			if (!StoredPnPFriendlyNames[i]) {
				StoredPnPFriendlyNames[i]=(PWSTR)CoTaskMemRealloc(NULL,16*sizeof(WCHAR));
				if (StoredPnPFriendlyNames[i])
					swprintf_s(StoredPnPFriendlyNames[i],16,L"Device%d",i+1);
			}
			MakeFriendlyNameUnique(i);
		}
		DWORD keep=0;
		for (DWORD i=0;i<StoredNumIds;i++) {
			if (ShouldHideWpdDevice(pDevMgr, StoredPnpDeviceIDs[i], StoredPnPFriendlyNames[i])) {
				CoTaskMemFree(StoredPnpDeviceIDs[i]);
				CoTaskMemFree(StoredPnPFriendlyNames[i]);
				StoredPnpDeviceIDs[i]=NULL;
				StoredPnPFriendlyNames[i]=NULL;
				continue;
			}
			if (keep!=i) {
				StoredPnpDeviceIDs[keep]=StoredPnpDeviceIDs[i];
				StoredPnPFriendlyNames[keep]=StoredPnPFriendlyNames[i];
				StoredDevices[keep]=StoredDevices[i];
				StoredEventCookies[keep]=StoredEventCookies[i];
				if (StoredDeviceDiag)
					StoredDeviceDiag[keep]=StoredDeviceDiag[i];
				StoredPnpDeviceIDs[i]=NULL;
				StoredPnPFriendlyNames[i]=NULL;
				StoredDevices[i]=NULL;
				StoredEventCookies[i]=NULL;
			}
			keep++;
		}
		StoredNumIds=keep;
		RefineNamesFromWpdModel();
	}
	return true;
}

/*
void logValue(PWSTR name,PWSTR text,HRESULT hr,PROPVARIANT* pr) {
	WCHAR buf[256];
	__try {
		if (!SUCCEEDED(hr)) {
			wsprintfW(buf,L"%s %s: Error=%d",name,text,hr);
		} else if (pr->vt==VT_ERROR) {
			wsprintfW(buf,L"%s %s: vt=VT_ERROR",name,text);
		} else if (pr->vt==VT_DATE) {
			SYSTEMTIME systime;
			hr=VariantTimeToSystemTime(pr->date,&systime);
			if (SUCCEEDED(hr))
				wsprintfW(buf,L"%s %s: VT_DATE=%d-%02d-%02d",name,text,systime.wYear,systime.wMonth,systime.wDay);
			else
				wsprintfW(buf,L"%s %s: VT_DATE invalid time: %d",name,text,hr);
		} else if (pr->vt==VT_FILETIME) {
			SYSTEMTIME systime;
			if (FileTimeToSystemTime(&pr->filetime,&systime))
				wsprintfW(buf,L"%s %s: VT_FILETIME=%d-%02d-%02d",name,text,systime.wYear,systime.wMonth,systime.wDay);
			else
				wsprintfW(buf,L"%s %s: VT_FILETIME invalid value",name,text);
		} else {
			wsprintfW(buf,L"%s %s: vt=%d, hr=%d",name,text,pr->vt,hr);
		}
		LogProcW(PluginNumber,MSGTYPE_DETAILS,buf);
	} __except (true) {
		LogProcW(PluginNumber,MSGTYPE_DETAILS,L"Exception in logValue");
	}
}

WCHAR lastbuf[2048]={0};
*/

#define COUNTOF(x) sizeof(x)/sizeof(x[0])

/*
DEFINE_GUID( WPD_PROPERTIES_MTP_VENDOR_EXTENDED_OBJECT_PROPS , 0x4d545058, 0x4fce, 0x4578, 0x95, 0xc8, 0x86, 0x98, 0xa9, 0xbc, 0xf, 0x49 );

WCHAR retbuf[128];

WCHAR* getNameFromPropertyKey(PROPERTYKEY* propkey,BOOL* unknownField) {
	WCHAR* p=NULL;
	__try {
		*unknownField=false;
		if (IsEqualGUID(propkey->fmtid,WPD_OBJECT_PROPERTIES_V1)) {
			switch(propkey->pid) {
				case 2:p=L"ID ";break;
				case 3:p=L"PARENT_ID ";break;
				case 4:p=L"NAME ";break;
				case 5:p=L"PERSISTENT_UNIQUE_ID ";break;
				case 6:p=L"FORMAT ";break;
				case 7:p=L"CONTENT_TYPE ";break;
				case 9:p=L"ISHIDDEN ";break;
				case 10:p=L"ISSYSTEM ";break;
				case 11:p=L"SIZE ";break;
				case 12:p=L"ORIGINAL_FILE_NAME ";break;
				case 13:p=L"NON_CONSUMABLE ";break;
				case 14:p=L"REFERENCES ";break;
				case 15:p=L"KEYWORDS ";break;
				case 16:p=L"SYNC_ID ";break;
				case 17:p=L"IS_DRM_PROTECTED ";break;
				case 18:p=L"DATE_CREATED ";*unknownField=true;break;
				case 19:p=L"DATE_MODIFIED ";*unknownField=true;break;
				case 20:p=L"DATE_AUTHORED ";*unknownField=true;break;
				case 21:p=L"BACK_REFERENCES ";break;
				case 23:p=L"CONTAINER_FUNCTIONAL_OBJECT_ID ";break;
				case 24:p=L"GENERATE_THUMBNAIL_FROM_RESOURCE ";break;
				case 25:p=L"HINT_LOCATION_DISPLAY_NAME ";break;
				case 26:p=L"CAN_DELETE ";break;
			}
		} else if (IsEqualGUID(propkey->fmtid,WPD_CONTACT_OBJECT_PROPERTIES_V1)) {
			switch(propkey->pid) {
				case 2:p=L"DISPLAY_NAME ";break;
			}
		} else if (IsEqualGUID(propkey->fmtid,WPD_FUNCTIONAL_OBJECT_PROPERTIES_V1)) {
			switch(propkey->pid) {
				case 2:p=L"FUNCTIONAL_OBJECT_CATEGORY ";break;
			}
		} else if (IsEqualGUID(propkey->fmtid,WPD_STORAGE_OBJECT_PROPERTIES_V1)) {
			switch(propkey->pid) {
				case 2:p=L"STORAGE_TYPE ";break;
				case 3:p=L"STORAGE_FILE_SYSTEM_TYPE ";break;
				case 4:p=L"STORAGE_CAPACITY ";break;
				case 5:p=L"STORAGE_FREE_SPACE_IN_BYTES ";break;
				case 6:p=L"STORAGE_FREE_SPACE_IN_OBJECTS ";break;
				case 7:p=L"STORAGE_DESCRIPTION ";break;
				case 8:p=L"STORAGE_SERIAL_NUMBER ";break;
				case 9:p=L"STORAGE_MAX_OBJECT_SIZE ";break;
				case 10:p=L"STORAGE_CAPACITY_IN_OBJECTS ";break;
				case 11:p=L"STORAGE_ACCESS_CAPABILITY ";break;
			}
		} else if (IsEqualGUID(propkey->fmtid,WPD_PROPERTIES_MTP_VENDOR_EXTENDED_OBJECT_PROPS)) {
			*unknownField=true;
			wsprintfW(retbuf,L"Vendor key %d ",propkey->pid);
			p=retbuf;
		}
		if (p==NULL) {
			*unknownField=true;
			retbuf[0]=0;
			StringFromGUID2(propkey->fmtid,retbuf,COUNTOF(retbuf)-1);
			if (retbuf[0]) {
				size_t L=wcslen(retbuf);
				_itow_s(propkey->pid,retbuf+L+1,COUNTOF(retbuf)-L-1,10);
				retbuf[L]=':';
				wcslcat(retbuf,L" ",COUNTOF(retbuf)-1);
			}
		}
		return p;
	} __except (true) {
		return L"Exception in getNameFromPropertyKey!";
	}
}
*/

static void ReleaseBatchValues(pLastFindStuct lf)
{
	if (!lf)
		return;
	for (DWORD i=0;i<NUM_OBJECTS_TO_REQUEST;i++)
		SAFE_RELEASE(lf->szObjectValues[i]);
}

class CBulkCb : public IPortableDevicePropertiesBulkCallback
{
	LONG m_ref;
	HANDLE m_done;
	CRITICAL_SECTION m_cs;
	pLastFindStuct m_lf;
	HRESULT m_hr;
public:
	CBulkCb(pLastFindStuct lf) : m_ref(1), m_done(NULL), m_lf(lf), m_hr(S_OK)
	{
		m_done=CreateEvent(NULL,TRUE,FALSE,NULL);
		InitializeCriticalSection(&m_cs);
	}
	~CBulkCb()
	{
		if (m_done)
			CloseHandle(m_done);
		DeleteCriticalSection(&m_cs);
	}
	/* Caller still owns lf. Further OnProgress calls must not touch it. */
	void Detach()
	{
		EnterCriticalSection(&m_cs);
		m_lf=NULL;
		LeaveCriticalSection(&m_cs);
	}
	HRESULT WaitDone(DWORD ms)
	{
		if (!m_done)
			return E_FAIL;
		if (WaitForSingleObject(m_done,ms)!=WAIT_OBJECT_0)
			return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
		return m_hr;
	}
	STDMETHODIMP QueryInterface(REFIID riid, void** ppv)
	{
		if (!ppv) return E_POINTER;
		if (IsEqualIID(riid,IID_IUnknown) || IsEqualIID(riid,IID_IPortableDevicePropertiesBulkCallback)) {
			*ppv=static_cast<IPortableDevicePropertiesBulkCallback*>(this);
			AddRef();
			return S_OK;
		}
		*ppv=NULL;
		return E_NOINTERFACE;
	}
	STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&m_ref); }
	STDMETHODIMP_(ULONG) Release()
	{
		LONG r=InterlockedDecrement(&m_ref);
		if (r==0)
			delete this;
		return r;
	}
	STDMETHODIMP OnStart(REFGUID) { return S_OK; }
	STDMETHODIMP OnProgress(REFGUID, IPortableDeviceValuesCollection* col)
	{
		if (!col)
			return S_OK;
		EnterCriticalSection(&m_cs);
		if (m_lf) {
			DWORD n=0;
			col->GetCount(&n);
			for (DWORD i=0;i<n;i++) {
				IPortableDeviceValues* v=NULL;
				if (FAILED(col->GetAt(i,&v)) || !v)
					continue;
				LPWSTR id=NULL;
				v->GetStringValue(WPD_OBJECT_ID,&id);
				BOOL kept=FALSE;
				if (id) {
					for (DWORD k=0;k<m_lf->szObjectIDsFetched;k++) {
						if (m_lf->szObjectIDArray[k] && wcscmp(m_lf->szObjectIDArray[k],id)==0) {
							SAFE_RELEASE(m_lf->szObjectValues[k]);
							m_lf->szObjectValues[k]=v;
							kept=TRUE;
							break;
						}
					}
					CoTaskMemFree(id);
				}
				if (!kept)
					SAFE_RELEASE(v);
			}
		}
		LeaveCriticalSection(&m_cs);
		return S_OK;
	}
	STDMETHODIMP OnEnd(REFGUID, HRESULT hrStatus)
	{
		m_hr=hrStatus;
		if (m_done)
			SetEvent(m_done);
		return S_OK;
	}
};

static BOOL g_bulkDisabled=FALSE;

static void PrefetchBatchValues(pLastFindStuct lf)
{
	ReleaseBatchValues(lf);
	// Small folders (device root, a few storages): lazy GetValues in PopulateFindDataW.
	// Bulk on many Android MTP stacks never calls OnEnd → used to block 20s per directory.
	if (g_bulkDisabled || !lf || !lf->pProperties || !lf->pPropertiesToRead || lf->szObjectIDsFetched<24)
		return;
	IPortableDevicePropertiesBulk* bulk=NULL;
	if (FAILED(lf->pProperties->QueryInterface(IID_IPortableDevicePropertiesBulk,(void**)&bulk)) || !bulk)
		return;
	IPortableDevicePropVariantCollection* ids=NULL;
	if (FAILED(CoCreateInstance(CLSID_PortableDevicePropVariantCollection,NULL,CLSCTX_INPROC_SERVER,
		IID_IPortableDevicePropVariantCollection,(void**)&ids))) {
		SAFE_RELEASE(bulk);
		return;
	}
	for (DWORD i=0;i<lf->szObjectIDsFetched;i++) {
		PROPVARIANT pv;
		PropVariantInit(&pv);
		pv.vt=VT_LPWSTR;
		pv.pwszVal=lf->szObjectIDArray[i];
		ids->Add(&pv);
		pv.vt=VT_EMPTY;
		pv.pwszVal=NULL;
	}
	CBulkCb* cb=new (std::nothrow) CBulkCb(lf);
	if (!cb) {
		SAFE_RELEASE(ids);
		SAFE_RELEASE(bulk);
		return;
	}
	GUID ctx=GUID_NULL;
	HRESULT hr=bulk->QueueGetValuesByObjectList(ids,lf->pPropertiesToRead,cb,&ctx);
	if (SUCCEEDED(hr))
		hr=bulk->Start(ctx);
	if (SUCCEEDED(hr)) {
		BOOL held=t_pluginLockHeld>0;
		if (held)
			LeaveCriticalSection(&g_cs);
		HRESULT waitHr=cb->WaitDone(800);
		if (FAILED(waitHr)) {
			/* Cancel returns before the worker stops. OnEnd is the
			   barrier; some MTP stacks never send it, so the wait is
			   bounded and Detach drops m_lf under the same lock as
			   OnProgress. */
			g_bulkDisabled=TRUE;
			bulk->Cancel(ctx);
			cb->WaitDone(2000);
		}
		cb->Detach();
		if (held)
			EnterCriticalSection(&g_cs);
		if (FAILED(waitHr))
			ReleaseBatchValues(lf);
	} else {
		g_bulkDisabled=TRUE;
		cb->Detach();
	}
	SAFE_RELEASE(cb);
	SAFE_RELEASE(ids);
	SAFE_RELEASE(bulk);
}

void EnsureWpdEventsAdvised(void)
{
	for (DWORD i=0;i<StoredNumIds;i++) {
		if (StoredDevices[i] && StoredEventCookies && StoredEventCookies[i]==NULL)
			AdviseWpdDevice(StoredDevices[i], &StoredEventCookies[i]);
	}
}

void PopulateFindDataW(PWSTR szObject,pLastFindStuct lf,WIN32_FIND_DATAW *FindData,int LocalTime)
{
	__try {
		memset(FindData,0,sizeof(WIN32_FIND_DATAW));
		wcslcpy(FindData->cFileName,szObject,MAX_PATH-2);
		FindData->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
		FindData->ftLastWriteTime.dwHighDateTime=FT_NO_TIME_HIGH;
		FindData->ftLastWriteTime.dwLowDateTime=FT_NO_TIME_LOW;
		FindData->nFileSizeHigh=0;
		FindData->nFileSizeLow=0;

/*		IPortableDeviceKeyCollection *pkeys=NULL;
		__int64 getvalueflag=0;
		DWORD count=0;
		BOOL fieldTypesChanged=FALSE;

		if (SUCCEEDED(lf->pProperties->GetSupportedProperties(szObject,&pkeys))) {
			if (pkeys!=NULL && SUCCEEDED(pkeys->GetCount(&count))) {
				WCHAR buf[2048];
				wcslcpy(buf,L"Supported:",COUNTOF(buf)-1);
				for (DWORD i=0;i<count;i++) {
					PROPERTYKEY propkey;
					if (SUCCEEDED(pkeys->GetAt(i,&propkey))) {
						BOOL unknownField=FALSE;
						WCHAR* p=getNameFromPropertyKey(&propkey,&unknownField);
						if (p!=NULL) {
							if (unknownField)
								getvalueflag|=(1LL<<i);
							wcslcat(buf,p,COUNTOF(buf)-1);
						}
					}
				}
				if (wcscmp(buf,lastbuf)) {
					fieldTypesChanged=true;
					LogProcW(PluginNumber,MSGTYPE_DETAILS,buf);
					wcslcpy(lastbuf,buf,COUNTOF(lastbuf)-1);
				}
			}
		} else
			LogProcW(PluginNumber,MSGTYPE_DETAILS,L"GetSupportedProperties failed.");
*/
		if (lf->pPropertiesToRead && lf->pProperties) {
			IPortableDeviceValues* pObjectProperties=NULL;
			BOOL ownProps=TRUE;
			HRESULT hr2=S_OK;
			DWORD idx=lf->szObjectIDLastRead;
			if (idx<lf->szObjectIDsFetched && lf->szObjectValues[idx] &&
				lf->szObjectIDArray[idx] && szObject && wcscmp(lf->szObjectIDArray[idx],szObject)==0) {
				pObjectProperties=lf->szObjectValues[idx];
				ownProps=FALSE;
				hr2=S_OK;
			} else {
				hr2=lf->pProperties->GetValues(szObject,
							lf->pPropertiesToRead,
							&pObjectProperties);
			}
			if (SUCCEEDED(hr2) && pObjectProperties) {
				PickObjectDisplayName(pObjectProperties, FindData->cFileName, MAX_PATH-2);

				if (!IsWpdFolderObject(pObjectProperties)) {
					FindData->dwFileAttributes=0;
					ULONGLONG sz=0;
					hr2=pObjectProperties->GetUnsignedLargeIntegerValue(WPD_OBJECT_SIZE,&sz);
					if (SUCCEEDED(hr2)) {
						FindData->nFileSizeHigh=(DWORD)(sz>>32);
						FindData->nFileSizeLow=(DWORD)(sz);
					}
				}
				BOOL hidden=FALSE;
				if (SUCCEEDED(pObjectProperties->GetBoolValue(WPD_OBJECT_ISHIDDEN,&hidden)) && hidden)
					FindData->dwFileAttributes|=FILE_ATTRIBUTE_HIDDEN;
				BOOL systemFile=FALSE;
				if (SUCCEEDED(pObjectProperties->GetBoolValue(WPD_OBJECT_ISSYSTEM,&systemFile)) && systemFile)
					FindData->dwFileAttributes|=FILE_ATTRIBUTE_SYSTEM;

				PROPVARIANT pr;
				/*if (fieldTypesChanged) {
					WCHAR buf[2048];
					buf[0]=0;
					wcslcat(buf,L"Field types:",COUNTOF(buf)-10);
					for (DWORD i=0;i<count;i++) {
						if (getvalueflag & (1LL<<i)) {
							PROPERTYKEY propkey;
							if (SUCCEEDED(pkeys->GetAt(i,&propkey))) {
								BOOL unknownField=FALSE;
								WCHAR* p=getNameFromPropertyKey(&propkey,&unknownField);
								pr.vt=VT_ERROR;
								hr2=pObjectProperties->GetValue(propkey,&pr);
								wcslcat(buf,p,COUNTOF(buf)-10);
								if (SUCCEEDED(hr2)) {
									wcslcat(buf,L"=",COUNTOF(buf)-10);
									_itow_s(pr.vt,buf+wcslen(buf),COUNTOF(buf)-wcslen(buf)-1,10);
									wcslcat(buf,L" ",COUNTOF(buf)-10);
								}
							}
						}
					}
					LogProcW(PluginNumber,MSGTYPE_DETAILS,buf);
				}
				hr2=pObjectProperties->GetValue(WPD_OBJECT_DATE_MODIFIED,&pr);
				logValue(FindData->cFileName,L"MODIFIED",hr2,&pr);
				hr2=pObjectProperties->GetValue(WPD_OBJECT_DATE_CREATED,&pr);
				logValue(FindData->cFileName,L"CREATED",hr2,&pr);
				*/
				hr2=pObjectProperties->GetValue(WPD_OBJECT_DATE_MODIFIED,&pr);
				if (!SUCCEEDED(hr2) || pr.vt==VT_ERROR || pr.date==29221)
					hr2=pObjectProperties->GetValue(WPD_OBJECT_DATE_CREATED,&pr);
				if (SUCCEEDED(hr2)) {
					SYSTEMTIME systime,systime2;
					if (pr.vt==VT_DATE) {
						VariantTimeToSystemTime(pr.date,&systime);
						if (!(systime.wYear==1980 && systime.wDay==1 && systime.wMonth==1 && systime.wMinute==0 && systime.wSecond==0) &&
							!(systime.wYear==1979 && systime.wDay==31 && systime.wMonth==12 && systime.wMinute==0 && systime.wSecond==0)) {
							if (LocalTime==2) {
								TzSpecificLocalTimeToSystemTime(NULL,&systime,&systime2);
								SystemTimeToFileTime(&systime2,&FindData->ftLastWriteTime);
							} else if (LocalTime==1) {
								FILETIME ftime;
								if (!SystemTimeToFileTime(&systime,&ftime)) {
									ftime.dwHighDateTime=0;
									ftime.dwLowDateTime=0;
								}
								LocalFileTimeToFileTime(&ftime,&FindData->ftLastWriteTime);
							} else {
								SystemTimeToFileTime(&systime,&FindData->ftLastWriteTime);
							}
						}
					} else if (pr.vt==VT_FILETIME) {
						FindData->ftLastWriteTime=pr.filetime;
					}
				}
				if (ownProps)
					SAFE_RELEASE(pObjectProperties);
			}
		}
	} __except (true) {
		LogProcW(PluginNumber,MSGTYPE_DETAILS,L"Exception in PopulateFindDataW");
	}
}

HANDLE __stdcall FsFindFirstW(WCHAR* Path,WIN32_FIND_DATAW *FindData)
{
	pLastFindStuct lf;
	WCHAR wcSearch[wdirtypemax];

	ComApartmentGuard comApt;
	if (!comApt.ok()) {
		SetLastError(ERROR_GEN_FAILURE);
		return INVALID_HANDLE_VALUE;
	}
	memset(FindData,0,sizeof(WIN32_FIND_DATAW));
	wcslcpy(wcSearch,Path,wdirtypemax-1);           // incl. Backslash!
	wcslcatbackslash(wcSearch,wdirtypemax-1);
	
	if (Path[0]=='\\') {
		LockPlugin();
		if (DeviceEventReceived) {
			DeviceEventReceived=false;
			InterlockedExchange(&g_cacheDirty,0);
			FreeAllDevices();
			ClearCache();
		} else if (InterlockedCompareExchange(&g_cacheDirty,0,1)) {
			ClearCache();
		}

		if (!InitFunctionsIfNeeded(TRUE)) {
			UnlockPlugin();
			/* Plugin root with nothing attached is an empty folder. */
			SetLastError(Path[1]==0 ? ERROR_NO_MORE_FILES : ERROR_FILE_NOT_FOUND);
			return INVALID_HANDLE_VALUE;
		}

		if (Path[1]==0) {  // Enum just the devices
			AppleMdResetSessionsCached();
			DWORD total=StoredNumIds+(DWORD)AppleMdCount();
			if (total==0) {
				UnlockPlugin();
				SetLastError(ERROR_NO_MORE_FILES);
				return INVALID_HANDLE_VALUE;
			}
			memset(FindData,0,sizeof(*FindData));
			FindData->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
			FindData->ftLastWriteTime.dwHighDateTime=FT_NO_TIME_HIGH;
			FindData->ftLastWriteTime.dwLowDateTime=FT_NO_TIME_LOW;
			if (StoredNumIds>0)
				wcslcpy(FindData->cFileName,StoredPnPFriendlyNames[0],MAX_PATH-2);
			else
				AppleMdGetName(0, FindData->cFileName, MAX_PATH-2);
			lf=(pLastFindStuct)malloc(sizeof(tLastFindStuct));
			memset(lf,0,sizeof(tLastFindStuct));
			wcslcpy(lf->Path,wcSearch,wdirtypemax-1);
			lf->pPnpDeviceLastRead=0;
			lf->listKind=0;
			UnlockPlugin();
			return (HANDLE)lf;
		} else {
			WCHAR devName[MAX_PATH];
			const WCHAR* pth=Path[0]=='\\' ? Path+1 : Path;
			wcslcpy(devName, pth, MAX_PATH-1);
			WCHAR* sl=wcschr(devName, '\\');
			WCHAR rel[wdirtypemax]=L"";
			if (sl) {
				sl[0]=0;
				wcslcpy(rel, sl+1, wdirtypemax-1);
				wcutlastbackslash(rel);
			}
			if (AppleMdIsDeviceName(devName)) {
				HANDLE ah=INVALID_HANDLE_VALUE;
				UnlockPlugin();
				if (!AppleMdFindFirst(devName, rel, FindData, &ah)) {
					SetLastError(ERROR_NO_MORE_FILES);
					return INVALID_HANDLE_VALUE;
				}
				lf=(pLastFindStuct)malloc(sizeof(tLastFindStuct));
				memset(lf,0,sizeof(tLastFindStuct));
				wcslcpy(lf->Path, wcSearch, wdirtypemax-1);
				lf->listKind=2;
				lf->appleFind=ah;
				return (HANDLE)lf;
			}
			IEnumPortableDeviceObjectIDs* pEnumObjectIDs;
			IPortableDeviceProperties* pProperties;
			HRESULT hr = GetFolderIDFromPathName(wcSearch,&pEnumObjectIDs,&pProperties,NULL,NULL);
			if (!SUCCEEDED(hr)) {
				UnlockPlugin();
				SetLastError(ERROR_FILE_NOT_FOUND);
				return INVALID_HANDLE_VALUE;
			}
			lf=(pLastFindStuct)malloc(sizeof(tLastFindStuct));
			memset(lf,0,sizeof(tLastFindStuct));
			wcslcpy(lf->Path,wcSearch,wdirtypemax-1);
			lf->listKind=1;
			lf->szObjectIDsFetched=0;
			lf->szObjectIDLastRead=0;
			hr = pEnumObjectIDs->Next(NUM_OBJECTS_TO_REQUEST,lf->szObjectIDArray,&lf->szObjectIDsFetched);
			if (!SUCCEEDED(hr) || lf->szObjectIDsFetched==0) {
				free(lf);
				SAFE_RELEASE(pEnumObjectIDs);
				SAFE_RELEASE(pProperties);
				UnlockPlugin();
				SetLastError(ERROR_NO_MORE_FILES);
				LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,"Directory is empty!");
				return INVALID_HANDLE_VALUE;
			}

			WCHAR buf1[wdirtypemax];
			wcslcpy(buf1,L"GET DIR ",wdirtypemax-1);
			wcslcat(buf1,Path,wdirtypemax-1);
			LogProcT(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,buf1);

			lf->pEnumObjectIDs=pEnumObjectIDs;
			lf->pProperties=pProperties;

			hr = CoCreateInstance(CLSID_PortableDeviceKeyCollection,NULL,
                      CLSCTX_INPROC_SERVER,
					  IID_IPortableDeviceKeyCollection,
                      (VOID**) &lf->pPropertiesToRead);
			if (SUCCEEDED(hr)) {
				IPortableDeviceValues* pObjectProperties=NULL;
				lf->pPropertiesToRead->Add(WPD_OBJECT_NAME);
				lf->pPropertiesToRead->Add(WPD_OBJECT_ORIGINAL_FILE_NAME);
				lf->pPropertiesToRead->Add(WPD_STORAGE_DESCRIPTION);
				lf->pPropertiesToRead->Add(WPD_FUNCTIONAL_OBJECT_CATEGORY);
				lf->pPropertiesToRead->Add(WPD_OBJECT_SIZE);
				lf->pPropertiesToRead->Add(WPD_OBJECT_DATE_MODIFIED);
				lf->pPropertiesToRead->Add(WPD_OBJECT_DATE_CREATED);  // for devices like some cameras which don't have the modified date
				lf->pPropertiesToRead->Add(WPD_OBJECT_CONTENT_TYPE);
				lf->pPropertiesToRead->Add(WPD_OBJECT_ISHIDDEN);
				lf->pPropertiesToRead->Add(WPD_OBJECT_ISSYSTEM);
			} else
				lf->pPropertiesToRead=NULL;

			lf->LocalTime=UseLocalTime(Path);
			PrefetchBatchValues(lf);
			PopulateFindDataW(lf->szObjectIDArray[0],lf,FindData,lf->LocalTime);
			RememberListedObject(lf, FindData, lf->szObjectIDArray[0]);
			lf->listedCount=1;
			UnlockPlugin();
			ProgressProcT(PluginNumber,lf->Path,FindData->cFileName,0);
			return (HANDLE)lf;
		}
	}
	SetLastError(ERROR_PATH_NOT_FOUND);
	return INVALID_HANDLE_VALUE;
}

BOOL __stdcall FsFindNextW(HANDLE Hdl,WIN32_FIND_DATAW *FindData)
{
	HRESULT hr;
	pLastFindStuct lf;

	if (IsAbortRequested())
		return false;

	lf=(pLastFindStuct)Hdl;
	if (lf->listKind==2) {
		return AppleMdFindNext(lf->appleFind, FindData);
	}
	LockPlugin();
	if (lf->listKind==0) {
		DWORD total=StoredNumIds+(DWORD)AppleMdCount();
		if (lf->pPnpDeviceLastRead+1<total) {
			lf->pPnpDeviceLastRead++;
			DWORD idx=lf->pPnpDeviceLastRead;
			memset(FindData,0,sizeof(*FindData));
			FindData->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
			FindData->ftLastWriteTime.dwHighDateTime=FT_NO_TIME_HIGH;
			FindData->ftLastWriteTime.dwLowDateTime=FT_NO_TIME_LOW;
			if (idx<StoredNumIds)
				wcslcpy(FindData->cFileName,StoredPnPFriendlyNames[idx],MAX_PATH-2);
			else
				AppleMdGetName((int)(idx-StoredNumIds), FindData->cFileName, MAX_PATH-2);
			UnlockPlugin();
			return true;
		}
	} else if (lf->pEnumObjectIDs) {
		if (lf->szObjectIDLastRead+1<lf->szObjectIDsFetched) {
			lf->szObjectIDLastRead++;
			hr=S_OK;
		} else {
			for (DWORD i=0;i<lf->szObjectIDsFetched;i++) {
				CoTaskMemFree(lf->szObjectIDArray[i]);
				lf->szObjectIDArray[i]=NULL;
			}
			lf->szObjectIDsFetched=0;
			lf->szObjectIDLastRead=0;
			ReleaseBatchValues(lf);
			hr = lf->pEnumObjectIDs->Next(NUM_OBJECTS_TO_REQUEST,lf->szObjectIDArray,&lf->szObjectIDsFetched);
			if (!SUCCEEDED(hr) || lf->szObjectIDsFetched==0) {
				SetLastError(ERROR_NO_MORE_FILES);
				for (DWORD i=0;i<lf->szObjectIDsFetched;i++) {
					CoTaskMemFree(lf->szObjectIDArray[i]);
					lf->szObjectIDArray[i]=NULL;
				}
				lf->szObjectIDsFetched=0;
				SAFE_RELEASE(lf->pEnumObjectIDs);
				SAFE_RELEASE(lf->pProperties);
				UnlockPlugin();
				return false;
			}
			PrefetchBatchValues(lf);
		}
		PopulateFindDataW(lf->szObjectIDArray[lf->szObjectIDLastRead],lf,FindData,lf->LocalTime);
		RememberListedObject(lf, FindData, lf->szObjectIDArray[lf->szObjectIDLastRead]);
		lf->listedCount++;
		DWORD n=lf->listedCount;
		UnlockPlugin();
		if ((n%16)==0) {
			if (ProgressProcT(PluginNumber,lf->Path,FindData->cFileName,(int)(n%99)))
				return false;
		}
		return true;
	}
	UnlockPlugin();
	return false;
}

int __stdcall FsFindClose(HANDLE Hdl)
{
	pLastFindStuct lf;
	lf=(pLastFindStuct)Hdl;
	if (lf->listKind==2 && lf->appleFind) {
		AppleMdFindClose(lf->appleFind);
		lf->appleFind=NULL;
	}
	SAFE_RELEASE(lf->pEnumObjectIDs);
	SAFE_RELEASE(lf->pProperties);
	SAFE_RELEASE(lf->pPropertiesToRead);
	for (DWORD i=0;i<lf->szObjectIDsFetched;i++) {
		if (lf->szObjectIDArray[i])
			CoTaskMemFree(lf->szObjectIDArray[i]);
		lf->szObjectIDArray[i]=NULL;
	}
	ReleaseBatchValues(lf);
	lf->szObjectIDsFetched=0;
	free(lf);
	return 0;
}

int __stdcall FsInitW(int PluginNr,tProgressProcW pProgressProcW,tLogProcW pLogProcW,tRequestProcW pRequestProcW)
{
	PluginNumber=PluginNr;
	ProgressProcW=pProgressProcW;
    LogProcW=pLogProcW;
    RequestProcW=pRequestProcW;
	return 0;
}

void FreeDeviceList()
{
	WaitDeviceTransfersIdle();
	for (DWORD i=0;i<StoredNumIds;i++) {
		if (StoredDevices && StoredDevices[i] && StoredEventCookies)
			UnadviseWpdDevice(StoredDevices[i], StoredEventCookies[i]);
		if (StoredPnpDeviceIDs)
			CoTaskMemFree(StoredPnpDeviceIDs[i]);
		if (StoredPnPFriendlyNames)
			CoTaskMemFree(StoredPnPFriendlyNames[i]);
		if (StoredDevices)
			SAFE_RELEASE(StoredDevices[i]);
	}
	if (StoredPnpDeviceIDs)
		free(StoredPnpDeviceIDs);
	if (StoredPnPFriendlyNames)
		free(StoredPnPFriendlyNames);
	if (StoredDevices)
		free(StoredDevices);
	if (StoredEventCookies)
		free(StoredEventCookies);
	if (StoredDeviceBusy)
		free(StoredDeviceBusy);
	if (StoredDeviceDiag)
		free(StoredDeviceDiag);
	StoredDeviceDiag=NULL;
	StoredPnpDeviceIDs=NULL;
	StoredPnPFriendlyNames=NULL;
	StoredDevices=NULL;
	StoredEventCookies=NULL;
	StoredDeviceBusy=NULL;
	StoredNumIds=0;
	connected=false;
}

void FreeAllDevices()
{
	FreeDeviceList();
	SAFE_RELEASE(pDevMgr);    // we must release this too, otherwise new devices are not seen!
	pDevMgr=NULL;
	initialized=false;
}

HRESULT DisConnectIfNeeded()
{
	if (initialized || pDevMgr || StoredNumIds) {
		FreeAllDevices();
		UnregisterNotification();
		return S_OK;
	} else
		return E_FAIL;
}

BOOL __stdcall FsDisconnectW(WCHAR* DisconnectRoot)
{
	AppleMdResetSessions();
	DisConnectIfNeeded();
	WCHAR buf1[MAX_PATH];
	wcslcpy(buf1,L"DISCONNECT ",MAX_PATH);
	if (DisconnectRoot)
		wcslcat(buf1,DisconnectRoot,MAX_PATH);
	LogProcT(PluginNumber,MSGTYPE_DISCONNECT,buf1);
	return TRUE;
}

#define ArraySize 128

// Returns 0 if not exists, 1 for files, 2 for folders
int NameExistsInEnum(IEnumPortableDeviceObjectIDs* pEnumObjectIDs,PWSTR pSearchName,IPortableDeviceProperties *pProperties,
	LPWSTR *pReturnedObjectId, LPCWSTR alsoName=NULL, LPWSTR *pAlsoId=NULL)
{
	int match=0;
	int alsoFound=0;
	IPortableDeviceKeyCollection* pPropertiesToRead=NULL;
	if (pAlsoId)
		*pAlsoId=NULL;
	if (!alsoName || !alsoName[0])
		alsoFound=1;
	HRESULT hr = CoCreateInstance(CLSID_PortableDeviceKeyCollection,
                      NULL,
                      CLSCTX_INPROC_SERVER,
					  IID_IPortableDeviceKeyCollection,
                      (VOID**) &pPropertiesToRead);
	if (SUCCEEDED(hr)) {
		pPropertiesToRead->Add(WPD_OBJECT_NAME);
		pPropertiesToRead->Add(WPD_OBJECT_ORIGINAL_FILE_NAME);
		pPropertiesToRead->Add(WPD_STORAGE_DESCRIPTION);
		pPropertiesToRead->Add(WPD_FUNCTIONAL_OBJECT_CATEGORY);
		pPropertiesToRead->Add(WPD_OBJECT_CONTENT_TYPE);
	} else
		return 0;

	DWORD  cFetched;
	do {
		cFetched = 0;
		PWSTR  szObjectIDArray[ArraySize] = {0};
		hr = pEnumObjectIDs->Next(ArraySize,szObjectIDArray,&cFetched);
		if (SUCCEEDED(hr)) {
			for (DWORD i=0;i<cFetched;i++) {
				IPortableDeviceValues* pObjectProperties=NULL;
				HRESULT hr2=pProperties->GetValues(szObjectIDArray[i],
						pPropertiesToRead,   // The properties we want to read
						&pObjectProperties); // Driver supplied property values for the specified object
				if (SUCCEEDED(hr2) && pObjectProperties) {
					WCHAR showname[MAX_PATH];
					PickObjectDisplayName(pObjectProperties, showname, MAX_PATH);
					if (!match && showname[0] && wcscmp(showname,pSearchName)==0) {
						match=IsWpdFolderObject(pObjectProperties) ? 2 : 1;
						if (pReturnedObjectId) {
							*pReturnedObjectId=szObjectIDArray[i];
							szObjectIDArray[i]=NULL;  // do not delete it!
						}
					} else if (!alsoFound && showname[0] && wcscmp(showname,alsoName)==0) {
						alsoFound=1;
						/* A folder named name.part is left alone. Delete is recursive. */
						if (pAlsoId && !IsWpdFolderObject(pObjectProperties)) {
							*pAlsoId=szObjectIDArray[i];
							szObjectIDArray[i]=NULL;
						}
					}
					SAFE_RELEASE(pObjectProperties);
					if (match && alsoFound)
						break;
				}
			}
			for (DWORD i=0;i<cFetched;i++)
				if (szObjectIDArray[i])
					CoTaskMemFree(szObjectIDArray[i]);
			if (match && alsoFound)
				break;
		} else
			break;
	} while (cFetched==ArraySize);
	SAFE_RELEASE(pPropertiesToRead);
	return match;
}

BOOL __stdcall FsMkDirW(WCHAR* Path)
{
	if (Path[0]!='\\')
		return false;
	BOOL result=false;

	ComApartmentGuard comApt;
	if (!comApt.ok())
		return false;
	if (!InitFunctionsIfNeeded(TRUE))
		return false;
	{
		WCHAR dev[MAX_PATH];
		const WCHAR* rp=Path[0]=='\\' ? Path+1 : Path;
		wcslcpy(dev, rp, MAX_PATH);
		WCHAR* sl=wcschr(dev, '\\');
		WCHAR rel[wdirtypemax]=L"";
		if (sl) {
			sl[0]=0;
			wcslcpy(rel, sl+1, wdirtypemax);
			wcutlastbackslash(rel);
		}
		if (AppleMdIsDeviceName(dev))
			return AppleMdMkDir(dev, rel);
	}

	LockPlugin();
	WCHAR wcSearch[wdirtypemax],*p;
	wcslcpy(wcSearch,Path,wdirtypemax-1);
	p=wcsrchr(wcSearch,'\\');
	if (p) {
		p[0]=0;
		p++;
		IEnumPortableDeviceObjectIDs* pEnumObjectIDs=NULL;
		IPortableDeviceProperties* pProperties=NULL;
		IPortableDeviceContent* pDeviceContent=NULL;
		LPWSTR pStorageID=NULL;
		HRESULT hr = GetFolderIDFromPathName(wcSearch,&pEnumObjectIDs,&pProperties,&pDeviceContent,&pStorageID);
		if (SUCCEEDED(hr)) {
			// Make sure that there isn't already a file with that name!
			int i=NameExistsInEnum(pEnumObjectIDs,p,pProperties,NULL);
			if (i!=0) {
				if (i==2)  // a folder?
					result=true;
				else
					result=false;
			} else {
				IPortableDeviceValues* pValues;
				hr = CoCreateInstance(CLSID_PortableDeviceValues,NULL,
					CLSCTX_INPROC_SERVER,IID_IPortableDeviceValues,(VOID**) &pValues);
				if (SUCCEEDED(hr)) {
					pValues->SetGuidValue(WPD_OBJECT_CONTENT_TYPE,WPD_CONTENT_TYPE_FOLDER);
					pValues->SetStringValue(WPD_OBJECT_PARENT_ID,pStorageID);
					pValues->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME,p);
					pValues->SetStringValue(WPD_OBJECT_NAME,p);

					LPWSTR NewObject=NULL;
					hr = pDeviceContent->CreateObjectWithPropertiesOnly( pValues,&NewObject);
					if SUCCEEDED(hr)
					{
						result=true;
						WCHAR buf1[wdirtypemax];
						wcslcpy(buf1,L"MKDIR ",wdirtypemax-1);
						wcslcat(buf1,Path,wdirtypemax-1);
						LogProcT(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,buf1);
					}
					if (NewObject)
						CoTaskMemFree(NewObject);
					SAFE_RELEASE(pValues);
				}
			}
			if (pStorageID)
				CoTaskMemFree(pStorageID);
			SAFE_RELEASE(pDeviceContent);
			SAFE_RELEASE(pEnumObjectIDs);
			SAFE_RELEASE(pProperties);
		}
	}
	UnlockPlugin();
	return result;
}

static BOOL IsLocalFsPath(LPCWSTR path)
{
	if (!path || !path[0])
		return FALSE;
	WCHAR c=path[0];
	if (path[1]==L':' && ((c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')))
		return TRUE;
	if (path[0]==L'\\' && path[1]==L'\\')
		return TRUE;
	return FALSE;
}

static BOOL SplitPluginPath(LPCWSTR path, WCHAR* dev, int devcch, WCHAR* rel, int relcch)
{
	if (dev && devcch>0)
		dev[0]=0;
	if (rel && relcch>0)
		rel[0]=0;
	if (!path || path[0]!=L'\\' || path[1]==L'\\' || path[1]==0)
		return FALSE;
	WCHAR tmp[wdirtypemax];
	wcslcpy(tmp, path+1, wdirtypemax-1);
	WCHAR* sl=wcschr(tmp, L'\\');
	if (sl) {
		*sl=0;
		if (rel)
			wcslcpy(rel, sl+1, relcch);
	}
	if (dev)
		wcslcpy(dev, tmp, devcch);
	return dev && dev[0]!=0;
}

static BOOL WpdCopyOrMoveObject(IPortableDeviceContent* content, LPWSTR objectId, LPWSTR destFolderId, BOOL move)
{
	if (!content || !objectId || !destFolderId)
		return FALSE;
	IPortableDevicePropVariantCollection* col=NULL;
	HRESULT hr=CoCreateInstance(CLSID_PortableDevicePropVariantCollection,NULL,
		CLSCTX_INPROC_SERVER,IID_IPortableDevicePropVariantCollection,(VOID**)&col);
	if (FAILED(hr) || !col)
		return FALSE;
	PROPVARIANT pv={0};
	PropVariantInit(&pv);
	pv.vt=VT_LPWSTR;
	pv.pwszVal=objectId;
	col->Add(&pv);
	pv.pwszVal=NULL;
	if (move)
		hr=content->Move(col, destFolderId, NULL);
	else
		hr=content->Copy(col, destFolderId, NULL);
	SAFE_RELEASE(col);
	return SUCCEEDED(hr) && hr!=S_FALSE;
}

static int CopyMoveViaLocalTemp(WCHAR* OldName, WCHAR* NewName, BOOL Move, BOOL OverWrite, RemoteInfoStruct* ri)
{
	WCHAR tmpDir[MAX_PATH];
	WCHAR tmpFile[MAX_PATH];
	if (!GetTempPathW(MAX_PATH, tmpDir) || !GetTempFileNameW(tmpDir, L"mdv", 0, tmpFile))
		return FS_FILE_WRITEERROR;
	int r=FsGetFileW(OldName, tmpFile, FS_COPYFLAGS_OVERWRITE, ri);
	if (r!=FS_FILE_OK) {
		DeleteFileT(tmpFile);
		return r;
	}
	int putFlags=OverWrite ? FS_COPYFLAGS_OVERWRITE : 0;
	r=FsPutFileW(tmpFile, NewName, putFlags);
	DeleteFileT(tmpFile);
	if (r==FS_FILE_OK && Move && !FsDeleteFileW(OldName))
		r=FS_FILE_WRITEERROR;
	return r;
}

struct DeleteCancelWatch {
	IPortableDevice* dev;
	HANDLE done;
};

static void WpdStrUtf8(LPCWSTR ws, char* out, int cch)
{
	int n, wlen;
	if (!out || cch<=1)
		return;
	out[0]=0;
	if (!ws || !ws[0])
		return;
	if (WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, cch, NULL, NULL)>0)
		return;
	wlen=(int)wcslen(ws);
	if (wlen>cch-1)
		wlen=cch-1;
	while (wlen>0) {
		n=WideCharToMultiByte(CP_UTF8, 0, ws, wlen, out, cch-1, NULL, NULL);
		if (n>0) {
			out[n]=0;
			return;
		}
		wlen=wlen>16 ? wlen/2 : wlen-1;
	}
}

static void WpdTraceAt(int level, const char* line)
{
	char path[MAX_PATH];
	DWORD n;
	FILE* f=NULL;
	SYSTEMTIME st;
	if (!line || !line[0] || level>PluginLogLevel())
		return;
	n=GetTempPathA(MAX_PATH, path);
	if (!n || n>=MAX_PATH-24)
		return;
	strcat_s(path, "mobiledevices.log");
	if (fopen_s(&f, path, "a")!=0 || !f)
		return;
	GetLocalTime(&st);
	fprintf(f, "[%02u:%02u:%02u.%03u] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, line);
	fclose(f);
}

static void WpdTrace(const char* line)
{
	WpdTraceAt(0, line);
}

static void WpdReportPartLeft(DWORD idx, LPCWSTR partName, HRESULT hr)
{
	BOOL ru=(GetPluginUiLanguage()==1);
	WCHAR shown[160];
	WCHAR msg[256];
	wcslcpy(shown, partName && partName[0] ? partName : L"*.part", 160);
	if (swprintf_s(msg, countof(msg),
		ru ? L"Файл записан как %s. Прежний файл уже удалён."
		   : L"Saved as %s. The previous file is already deleted.",
		shown)<0)
		wcslcpy(msg, ru ? L"Файл остался с суффиксом .part. Прежний файл уже удалён."
		               : L"File kept the .part suffix. The previous file is already deleted.", 256);
	SetWpdLastError(idx, ru ? L"Переименование" : L"Rename", (DWORD)hr, msg);
}

static DWORD WINAPI DeleteCancelThread(LPVOID arg)
{
	DeleteCancelWatch* w=(DeleteCancelWatch*)arg;
	if (!w)
		return 0;
	DWORD start=GetTickCount();
	HRESULT com=CoInitializeEx(NULL, COINIT_MULTITHREADED);
	for (;;) {
		if (WaitForSingleObject(w->done, 200)==WAIT_OBJECT_0)
			break;
		// A cold Android MTP stack can spend one or two minutes on the first
		// delete. Cancel only a real hang, or an explicit abort.
		if (IsAbortRequested() || GetTickCount()-start>=180000) {
			WpdTrace("wpd delete cancel");
			if (w->dev)
				w->dev->Cancel();
			break;
		}
	}
	if (SUCCEEDED(com))
		CoUninitialize();
	if (w->dev)
		w->dev->Release();
	if (w->done)
		CloseHandle(w->done);
	free(w);
	return 0;
}

static BOOL WpdDeleteSucceeded(HRESULT hr, IPortableDevicePropVariantCollection* results)
{
	DWORD i, n=0;
	if (hr==S_OK)
		return TRUE;
	if (hr!=S_FALSE || !results)
		return FALSE;
	if (FAILED(results->GetCount(&n)) || n==0)
		return FALSE;
	for (i=0;i<n;i++) {
		PROPVARIANT pv;
		HRESULT item=E_FAIL;
		PropVariantInit(&pv);
		if (FAILED(results->GetAt(i, &pv)))
			return FALSE;
		if (pv.vt==VT_ERROR)
			item=pv.scode;
		else if (pv.vt==VT_I4)
			item=pv.lVal;
		else if (pv.vt==VT_UI4)
			item=(HRESULT)pv.ulVal;
		PropVariantClear(&pv);
		if (FAILED(item))
			return FALSE;
	}
	return TRUE;
}

static HRESULT WpdDeleteObject(IPortableDeviceContent* content, LPCWSTR objectId)
{
	IPortableDevicePropVariantCollection* col=NULL;
	PROPVARIANT pv;
	HRESULT hr;
	size_t len;
	DWORD flags[2];
	int attempt;
	char line[160];
	char id8[48];
	if (!content || !objectId || !objectId[0])
		return E_INVALIDARG;
	hr=CoCreateInstance(CLSID_PortableDevicePropVariantCollection, NULL,
		CLSCTX_INPROC_SERVER, IID_IPortableDevicePropVariantCollection, (VOID**)&col);
	if (FAILED(hr) || !col)
		return FAILED(hr) ? hr : E_FAIL;
	PropVariantInit(&pv);
	pv.vt=VT_LPWSTR;
	len=wcslen(objectId)+1;
	pv.pwszVal=(LPWSTR)CoTaskMemAlloc(len*sizeof(WCHAR));
	if (!pv.pwszVal) {
		SAFE_RELEASE(col);
		return E_OUTOFMEMORY;
	}
	wcscpy_s(pv.pwszVal, len, objectId);
	hr=col->Add(&pv);
	PropVariantClear(&pv);
	if (FAILED(hr)) {
		SAFE_RELEASE(col);
		return hr;
	}
	id8[0]=0;
	if (WideCharToMultiByte(CP_UTF8, 0, objectId, -1, id8, (int)sizeof(id8)-1, NULL, NULL)<=0)
		id8[0]=0;
	id8[sizeof(id8)-1]=0;
	// Android accepts the same recursive delete Explorer and PortaDev send.
	// NO_RECURSION is the fallback for devices that reject the recursive flag.
	flags[0]=PORTABLE_DEVICE_DELETE_WITH_RECURSION;
	flags[1]=PORTABLE_DEVICE_DELETE_NO_RECURSION;
	hr=E_FAIL;
	for (attempt=0; attempt<2; attempt++) {
		IPortableDevicePropVariantCollection* results=NULL;
		hr=content->Delete(flags[attempt], col, &results);
		sprintf_s(line, "wpd delete hr=0x%08lX rec=%lu id=%s",
			(unsigned long)hr, (unsigned long)flags[attempt], id8);
		WpdTraceAt(2, line);
		if (WpdDeleteSucceeded(hr, results)) {
			SAFE_RELEASE(results);
			SAFE_RELEASE(col);
			return S_OK;
		}
		SAFE_RELEASE(results);
		if (hr==HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
			SAFE_RELEASE(col);
			return S_OK;
		}
	}
	WpdTrace(line);
	SAFE_RELEASE(col);
	return FAILED(hr) ? hr : E_FAIL;
}

static IPortableDevice* EnsureStoredDeviceByPath(LPCWSTR path)
{
	LockPlugin();
	IPortableDevice* dev=FindStoredDeviceByPath(path);
	if (dev) {
		dev->AddRef();
		UnlockPlugin();
		return dev;
	}
	DWORD idx=FindStoredDeviceIndexByPath(path);
	if (idx!=(DWORD)-1 && StoredPnpDeviceIDs && StoredPnpDeviceIDs[idx]) {
		if (SUCCEEDED(OpenWpdDevice(StoredPnpDeviceIDs[idx], &dev, idx)) && dev) {
			StoredDevices[idx]=dev;
			dev->AddRef();
		}
	}
	UnlockPlugin();
	return dev;
}

BOOL __stdcall FsDeleteFileW(WCHAR* RemoteName)
{
	if (!RemoteName || RemoteName[0]!='\\')
		return false;

	ComApartmentGuard comApt;
	if (!comApt.ok())
		return false;
	if (!InitFunctionsIfNeeded(TRUE))
		return false;
	{
		WCHAR dev[MAX_PATH];
		WCHAR wcTmp[wdirtypemax];
		wcslcpy(wcTmp, RemoteName, wdirtypemax-1);
		int tl=(int)wcslen(wcTmp)-1;
		if (tl>=0 && wcTmp[tl]=='\\')
			wcTmp[tl]=0;
		const WCHAR* rp=wcTmp[0]=='\\' ? wcTmp+1 : wcTmp;
		wcslcpy(dev, rp, MAX_PATH);
		WCHAR* sl=wcschr(dev, '\\');
		WCHAR rel[wdirtypemax]=L"";
		if (sl) {
			sl[0]=0;
			wcslcpy(rel, sl+1, wdirtypemax);
		}
		if (AppleMdIsDeviceName(dev))
			return AppleMdDelete(dev, rel);
	}

	IPortableDevice* dev=EnsureStoredDeviceByPath(RemoteName);
	HANDLE done=CreateEventW(NULL, TRUE, FALSE, NULL);
	HANDLE th=NULL;
	if (dev && done) {
		DeleteCancelWatch* w=(DeleteCancelWatch*)calloc(1, sizeof(DeleteCancelWatch));
		if (w) {
			w->dev=dev;
			dev->AddRef();
			DuplicateHandle(GetCurrentProcess(), done, GetCurrentProcess(),
				&w->done, 0, FALSE, DUPLICATE_SAME_ACCESS);
			th=CreateThread(NULL, 0, DeleteCancelThread, w, 0, NULL);
			if (!th) {
				dev->Release();
				if (w->done)
					CloseHandle(w->done);
				free(w);
			}
		}
	}
	TransferScope xfer(dev);

	LockPlugin();
	WCHAR wcSearch[wdirtypemax];
	wcslcpy(wcSearch,RemoteName,wdirtypemax-1);
	int l=(int)wcslen(wcSearch)-1;
	if (l>=0 && wcSearch[l]=='\\')
		wcSearch[l]=0;
	BOOL result=false;
	LPWSTR p=wcsrchr(wcSearch,'\\');
	if (p) {
		p[0]=0;
		p++;
		IEnumPortableDeviceObjectIDs* pEnumObjectIDs=NULL;
		IPortableDeviceProperties* pProperties=NULL;
		IPortableDeviceContent* pDeviceContent=NULL;
		LPWSTR pStorageID=NULL;
		LPWSTR pItemStorageID=NULL;
		HRESULT hr = GetFolderIDFromPathName(wcSearch,&pEnumObjectIDs,&pProperties,&pDeviceContent,&pStorageID);
		int kind=0;
		if (SUCCEEDED(hr))
			kind=NameExistsInEnum(pEnumObjectIDs,p,pProperties,&pItemStorageID);
		// Close the parent listing before Delete. Android MTP serves one
		// request at a time, and an open enumeration makes Delete do nothing.
		SAFE_RELEASE(pEnumObjectIDs);
		SAFE_RELEASE(pProperties);
		if (pStorageID) {
			CoTaskMemFree(pStorageID);
			pStorageID=NULL;
		}
		UnlockPlugin();
		if (kind!=0 && pItemStorageID && pDeviceContent) {
			hr=WpdDeleteObject(pDeviceContent, pItemStorageID);
			if (hr==S_OK) {
				LockPlugin();
				RemoveFullPathFromCache(RemoteName);
				UnlockPlugin();
				result=true;
			} else {
				DWORD didx=FindStoredDeviceIndexByPath(RemoteName);
				BOOL ru=(GetPluginUiLanguage()==1);
				SetWpdLastError(didx, ru ? L"Удаление" : L"Delete", hr, DecodeWpdHResult(hr, ru));
			}
		} else
			WpdTrace("wpd delete not found");
		if (pItemStorageID)
			CoTaskMemFree(pItemStorageID);
		SAFE_RELEASE(pDeviceContent);
	} else {
		UnlockPlugin();
	}
	if (done) {
		SetEvent(done);
		if (th) {
			WaitForSingleObject(th, 3000);
			CloseHandle(th);
		}
		CloseHandle(done);
	}
	if (dev)
		dev->Release();
	return result;
}

BOOL __stdcall FsRemoveDirW(WCHAR* RemoteName)
{
	if (RemoteName[0]!='\\')
		return false;
	return FsDeleteFileW(RemoteName);
}

static int WpdBackupName(WCHAR* dst, int cch, const WCHAR* name)
{
	if (!dst || cch<=0 || !name || !name[0])
		return 0;
	return swprintf_s(dst, (size_t)cch, L"%s.mdold", name)>0;
}

/* 1 when the name the file list shows was written. */
static int WpdApplyName(IPortableDeviceProperties* props, LPCWSTR objectId, LPCWSTR name)
{
	IPortableDeviceValues* vals=NULL;
	IPortableDeviceValues* res=NULL;
	HRESULT hrSet, hrOrig;
	int ok;
	if (!props || !objectId || !objectId[0] || !name || !name[0])
		return 0;
	if (FAILED(CoCreateInstance(CLSID_PortableDeviceValues, NULL, CLSCTX_INPROC_SERVER,
		IID_IPortableDeviceValues, (void**)&vals)) || !vals)
		return 0;
	vals->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, name);
	vals->SetStringValue(WPD_OBJECT_NAME, name);
	hrOrig=E_FAIL;
	hrSet=props->SetValues(objectId, vals, &res);
	if (hrSet!=S_OK && res)
		res->GetErrorValue(WPD_OBJECT_ORIGINAL_FILE_NAME, &hrOrig);
	SAFE_RELEASE(res);
	ok=WpdOrigNameSet((long)hrSet, (long)hrOrig);
	if (!ok) {
		hrOrig=E_FAIL;
		vals->Clear();
		vals->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, name);
		hrSet=props->SetValues(objectId, vals, &res);
		if (hrSet!=S_OK && res)
			res->GetErrorValue(WPD_OBJECT_ORIGINAL_FILE_NAME, &hrOrig);
		SAFE_RELEASE(res);
		ok=WpdOrigNameSet((long)hrSet, (long)hrOrig);
	}
	SAFE_RELEASE(vals);
	return ok;
}

/* Drop the parked object only after the source has the destination name. */
static void WpdFinishPark(int parked, int moved, IPortableDeviceProperties* props,
	IPortableDeviceContent* content, LPWSTR parkId, const WCHAR* destName)
{
	struct ReplaceAct act;
	int restored=1;
	if (!parked || !props || !parkId || !destName)
		return;
	ReplaceDrops(1, moved, 1, &act);
	if (act.unpark)
		restored=WpdApplyName(props, parkId, destName);
	ReplaceDrops(1, moved, restored, &act);
	if (act.unpark && !restored)
		WpdTrace("wpd rename restore failed");
	if (act.drop_backup && content && WpdDeleteObject(content, parkId)!=S_OK)
		WpdTrace("wpd rename drop old failed");
}

int __stdcall FsRenMovFileW(WCHAR* OldName,WCHAR* NewName,BOOL Move,BOOL OverWrite,RemoteInfoStruct* ri)
{
	if (!OldName || !NewName || !OldName[0] || !NewName[0])
		return FS_FILE_NOTFOUND;

	ComApartmentGuard comApt;
	if (!comApt.ok())
		return FS_FILE_READERROR;

	int err=ProgressProcT(PluginNumber,OldName,NewName,0);
	if (err)
		return FS_FILE_USERABORT;

	if (!InitFunctionsIfNeeded(TRUE))
		return FS_FILE_READERROR;

	BOOL oldLocal=IsLocalFsPath(OldName);
	BOOL newLocal=IsLocalFsPath(NewName);
	if (oldLocal && !newLocal && NewName[0]=='\\') {
		int flags=OverWrite ? FS_COPYFLAGS_OVERWRITE : 0;
		if (Move)
			flags|=FS_COPYFLAGS_MOVE;
		return FsPutFileW(OldName, NewName, flags);
	}
	if (newLocal && !oldLocal && OldName[0]=='\\') {
		int flags=OverWrite ? FS_COPYFLAGS_OVERWRITE : 0;
		if (Move)
			flags|=FS_COPYFLAGS_MOVE;
		return FsGetFileW(OldName, NewName, flags, ri);
	}
	if (oldLocal || newLocal)
		return FS_FILE_NOTFOUND;
	if (OldName[0]!='\\' || NewName[0]!='\\')
		return FS_FILE_NOTFOUND;

	WCHAR oldDev[MAX_PATH], newDev[MAX_PATH];
	if (!SplitPluginPath(OldName, oldDev, MAX_PATH, NULL, 0) ||
		!SplitPluginPath(NewName, newDev, MAX_PATH, NULL, 0))
		return FS_FILE_NOTFOUND;

	if (AppleMdIsDeviceName(oldDev) || AppleMdIsDeviceName(newDev))
		return CopyMoveViaLocalTemp(OldName, NewName, Move, OverWrite, ri);
	if (_wcsicmp(oldDev, newDev)!=0)
		return CopyMoveViaLocalTemp(OldName, NewName, Move, OverWrite, ri);

	LockPlugin();
	WCHAR buf1[wdirtypemax];
	if (Move)
		wcscpy_s(buf1,6,L"MOVE ");
	else
		wcscpy_s(buf1,6,L"COPY ");

	WCHAR WOldName[wdirtypemax],*p,*p2;
	WCHAR WNewName[wdirtypemax];
	wcslcpy(WOldName,OldName,wdirtypemax-1);
	wcslcpy(WNewName,NewName,wdirtypemax-1);
	p=wcsrchr(WOldName,'\\');
	p2=wcsrchr(WNewName,'\\');
	int result=FS_FILE_NOTFOUND;
	if (p && p2) {
		IEnumPortableDeviceObjectIDs* pEnumObjectIDs=NULL;
		IEnumPortableDeviceObjectIDs* pEnumObjectIDs2=NULL;
		IPortableDeviceProperties* pProperties=NULL;
		IPortableDeviceProperties* pProperties2=NULL;
		IPortableDeviceContent* pDeviceContent=NULL;
		IPortableDeviceContent* pDeviceContent2=NULL;
		LPWSTR pStorageID=NULL;
		LPWSTR pStorageID2=NULL;
		LPWSTR pItemStorageID=NULL;

		p[0]=0;
		p++;
		p2[0]=0;
		p2++;
		BOOL samedir=wcscmp(WOldName,WNewName)==0;
		BOOL samename=wcscmp(p,p2)==0;
		if (samedir && samename)
			result=FS_FILE_OK;
		else if (!samename && samedir) {
			result=FS_FILE_NOTSUPPORTED;
			HRESULT hr = GetFolderIDFromPathName(WOldName,&pEnumObjectIDs,&pProperties,&pDeviceContent,&pStorageID);
			if (SUCCEEDED(hr)) {
				int i=NameExistsInEnum(pEnumObjectIDs,p,pProperties,&pItemStorageID);
				LPWSTR pDestStorageID=NULL;
				int i2=0;
				if (pEnumObjectIDs)
					pEnumObjectIDs->Reset();
				i2=NameExistsInEnum(pEnumObjectIDs,p2,pProperties,&pDestStorageID);
				if (i2 && pDestStorageID && pItemStorageID && wcscmp(pDestStorageID,pItemStorageID)==0) {
					i2=0;
					CoTaskMemFree(pDestStorageID);
					pDestStorageID=NULL;
				}
				int parked=0;
				if (i2) {
					if (i2==2)
						result=FS_FILE_WRITEERROR;
					else if (OverWrite) {
						WCHAR bak[wdirtypemax];
						if (i && pItemStorageID && pDestStorageID &&
							WpdBackupName(bak, wdirtypemax, p2) &&
							WpdApplyName(pProperties, pDestStorageID, bak))
							parked=1;
						else {
							result=FS_FILE_WRITEERROR;
							i=0;
						}
					} else {
						i=0;
						result=FS_FILE_EXISTS;
					}
				}
				if (i!=0 && pItemStorageID) {
					int moved=WpdApplyName(pProperties, pItemStorageID, p2);
					WpdFinishPark(parked, moved, pProperties, pDeviceContent, pDestStorageID, p2);
					if (moved) {
						RemoveFullPathFromCache(OldName);
						RemoveFullPathFromCache(NewName);
						result=FS_FILE_OK;
					} else
						result=FS_FILE_WRITEERROR;
				} else if (parked)
					WpdFinishPark(1, 0, pProperties, pDeviceContent, pDestStorageID, p2);
				if (pDestStorageID)
					CoTaskMemFree(pDestStorageID);
			}
		} else {
			int parked=0;
			LPWSTR pDestCross=NULL;
			HRESULT hr = GetFolderIDFromPathName(WOldName,&pEnumObjectIDs,&pProperties,&pDeviceContent,&pStorageID);
			if (SUCCEEDED(hr)) {
				hr = GetFolderIDFromPathName(WNewName,&pEnumObjectIDs2,&pProperties2,&pDeviceContent2,&pStorageID2);
				if (FAILED(hr))
					result=FS_FILE_WRITEERROR;
			} else
				result=FS_FILE_READERROR;
			if (SUCCEEDED(hr)) {
				int i=NameExistsInEnum(pEnumObjectIDs,p,pProperties,&pItemStorageID);
				int i2=NameExistsInEnum(pEnumObjectIDs2,p2,pProperties2,&pDestCross);
				if (i2) {
					if (i2==2)
						result=FS_FILE_WRITEERROR;
					else if (OverWrite) {
						WCHAR bak[wdirtypemax];
						if (i && pItemStorageID && pDestCross &&
							WpdBackupName(bak, wdirtypemax, p2) &&
							WpdApplyName(pProperties2, pDestCross, bak))
							parked=1;
						else {
							result=FS_FILE_WRITEERROR;
							i=0;
						}
					} else {
						i=0;
						result=FS_FILE_EXISTS;
					}
				}
				if (i!=0 && pItemStorageID && result!=FS_FILE_EXISTS && result!=FS_FILE_WRITEERROR) {
					BOOL didMove=FALSE;
					BOOL didCopy=FALSE;
					if (Move)
						didMove=WpdCopyOrMoveObject(pDeviceContent,pItemStorageID,pStorageID2,TRUE);
					if (!didMove)
						didCopy=WpdCopyOrMoveObject(pDeviceContent,pItemStorageID,pStorageID2,FALSE);
					if (didMove || didCopy) {
						result=FS_FILE_OK;
						if (!samename && pProperties2) {
							if (pEnumObjectIDs2)
								pEnumObjectIDs2->Reset();
							LPWSTR copiedId=NULL;
							int found=NameExistsInEnum(pEnumObjectIDs2,p,pProperties2,&copiedId);
							if (found==1 && copiedId) {
								IPortableDeviceValues* nv=NULL;
								if (SUCCEEDED(CoCreateInstance(CLSID_PortableDeviceValues,NULL,
									CLSCTX_INPROC_SERVER,IID_IPortableDeviceValues,(VOID**)&nv)) && nv) {
									nv->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, p2);
									nv->SetStringValue(WPD_OBJECT_NAME, p2);
									HRESULT hrn=pProperties2->SetValues(copiedId,nv,NULL);
									if (FAILED(hrn)) {
										nv->Clear();
										nv->SetStringValue(WPD_OBJECT_NAME, p2);
										hrn=pProperties2->SetValues(copiedId,nv,NULL);
									}
									if (FAILED(hrn))
										result=FS_FILE_WRITEERROR;
									SAFE_RELEASE(nv);
								}
								CoTaskMemFree(copiedId);
							} else if (!didMove) {
								result=FS_FILE_WRITEERROR;
							}
						}
						if (result==FS_FILE_OK && didCopy && Move && !FsDeleteFileW(OldName))
							result=FS_FILE_WRITEERROR;
						if (result==FS_FILE_OK) {
							RemoveFullPathFromCache(OldName);
							RemoveFullPathFromCache(NewName);
						}
					}
					if (result!=FS_FILE_OK && result!=FS_FILE_EXISTS)
						result=CopyMoveViaLocalTemp(OldName, NewName, Move, OverWrite, ri);
				}
			}
			if (result==FS_FILE_NOTFOUND)
				result=CopyMoveViaLocalTemp(OldName, NewName, Move, OverWrite, ri);
			if (parked)
				WpdFinishPark(1, result==FS_FILE_OK, pProperties2, pDeviceContent2, pDestCross, p2);
			if (pDestCross)
				CoTaskMemFree(pDestCross);
		}
		if (pItemStorageID)
			CoTaskMemFree(pItemStorageID);
		if (pStorageID)
			CoTaskMemFree(pStorageID);
		if (pStorageID2)
			CoTaskMemFree(pStorageID2);
		SAFE_RELEASE(pDeviceContent);
		SAFE_RELEASE(pDeviceContent2);
		SAFE_RELEASE(pEnumObjectIDs);
		SAFE_RELEASE(pEnumObjectIDs2);
		SAFE_RELEASE(pProperties);
		SAFE_RELEASE(pProperties2);
	}
	UnlockPlugin();
	if (result==FS_FILE_OK) {
		err=ProgressProcT(PluginNumber,OldName,NewName,100);
		if (err)
			return FS_FILE_USERABORT;
		wcslcat(buf1,OldName,wdirtypemax-1);
		wcslcat(buf1,L"->",wdirtypemax-1);
		wcslcat(buf1,NewName,wdirtypemax-1);
		LogProcT(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,buf1);
	}
	return result;
}

int __stdcall FsGetFileW(WCHAR* RemoteName,WCHAR* LocalName,int CopyFlags,RemoteInfoStruct* ri)
{
    int err;
	BOOL OverWrite,Resume,Move;

	OverWrite=CopyFlags & FS_COPYFLAGS_OVERWRITE;
	Resume=CopyFlags & FS_COPYFLAGS_RESUME;
	Move=CopyFlags & FS_COPYFLAGS_MOVE;
	
	if (RemoteName[0]!='\\')
		return FS_FILE_NOTFOUND;
	if (Resume)
		return FS_FILE_NOTSUPPORTED;

	if (!OverWrite) {
		WIN32_FIND_DATAW fd;
		HANDLE hd;
		hd=FindFirstFileT(LocalName,&fd);
		if (hd!=INVALID_HANDLE_VALUE) {
			FindClose(hd);
			return FS_FILE_EXISTS;
		}
	}

	err=ProgressProcT(PluginNumber,RemoteName,LocalName,0);
	if (err)
		return FS_FILE_USERABORT;

	ComApartmentGuard comApt;
	if (!comApt.ok())
		return FS_FILE_READERROR;
	if (!InitFunctionsIfNeeded(TRUE))
		return FS_FILE_READERROR;

	WCHAR WLocalName[wdirtypemax];
	WCHAR WRemoteName[wdirtypemax];
	wcslcpy(WLocalName,LocalName,wdirtypemax-1);
	wcslcpy(WRemoteName,RemoteName,wdirtypemax-1);
	{
		WCHAR dev[MAX_PATH];
		const WCHAR* rp=WRemoteName[0]=='\\' ? WRemoteName+1 : WRemoteName;
		wcslcpy(dev, rp, MAX_PATH-1);
		WCHAR* sl=wcschr(dev, '\\');
		WCHAR rel[wdirtypemax]=L"";
		if (sl) {
			sl[0]=0;
			wcslcpy(rel, sl+1, wdirtypemax-1);
		}
		if (AppleMdIsDeviceName(dev)) {
			FILETIME* mt=NULL;
			if (ri && !(ri->LastWriteTime.dwHighDateTime==FT_NO_TIME_HIGH))
				mt=&ri->LastWriteTime;
			ULONGLONG sz=0;
			if (ri)
				sz=MakeU64(ri->SizeLow, ri->SizeHigh);
			int r=AppleMdGetFile(dev, rel, WLocalName, sz, mt);
			if (r==FS_FILE_OK && Move && !AppleMdDelete(dev, rel))
				r=FS_FILE_WRITEERROR;
			return r;
		}
	}
	LPWSTR pItemStorageID=NULL;
	IPortableDeviceContent* pDeviceContent=NULL;
	LockPlugin();
	TransferScope xfer(FindStoredDeviceByPath(WRemoteName));
	HRESULT hr = GetFolderIDFromPathName(WRemoteName,NULL,NULL,&pDeviceContent,&pItemStorageID);
	ULONGLONG totalsize=0;
	ULONGLONG totalcopied=0;
	if (ri)
		totalsize=MakeU64(ri->SizeLow, ri->SizeHigh);
	{
		char line[320], rem8[180];
		WpdStrUtf8(WRemoteName, rem8, sizeof(rem8));
		_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd get start move=%d size=%llu path=%s",
			Move ? 1 : 0, (unsigned long long)totalsize, rem8);
		WpdTraceAt(1, line);
	}
	int result=FS_FILE_READERROR;
	IPortableDeviceResources *pResources=NULL;
	IStream *pStream=NULL;
	if (FAILED(hr) || !pDeviceContent) {
		char line[160];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd get folder fail hr=0x%08lX", (unsigned long)hr);
		WpdTrace(line);
	}
	if (SUCCEEDED(hr) && pDeviceContent) {
		hr=pDeviceContent->Transfer(&pResources);
		DWORD driverBuf=32768;
		if (SUCCEEDED(hr) && pResources)
			hr= pResources->GetStream(pItemStorageID,
				WPD_RESOURCE_DEFAULT,
				STGM_READ,
				&driverBuf,
				&pStream);
		if (!(SUCCEEDED(hr) && pStream))
			ObjCacheRemoveExact(WRemoteName);
		if (SUCCEEDED(hr) && pStream) {
			if (driverBuf<1024)
				driverBuf=1024;
			/* Ask for 1 MB. A stack that rejects that falls back once,
			   and later files use the size that worked. */
			DWORD readSize=driverBuf;
			if (g_wpdReadChunk>readSize)
				readSize=g_wpdReadChunk;
			if (readSize>4*1024*1024)
				readSize=4*1024*1024;
			BOOL tryLarge=(readSize>driverBuf);
			char* buf=(char*)malloc(readSize);
			if (!buf && tryLarge) {
				readSize=driverBuf;
				tryLarge=FALSE;
				buf=(char*)malloc(readSize);
			}
			if (!buf) {
				result=FS_FILE_READERROR;
			} else {
				DWORD xferDev=FindStoredDeviceIndexByPath(WRemoteName);
				TransferBegin(xferDev);
				UnlockPlugin();
				DWORD BytesRead,BytesWritten;
				HANDLE f=CreateFileT(LocalName,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,CREATE_ALWAYS,0,NULL);
				if (f!=INVALID_HANDLE_VALUE) {
					DWORD lasttime=GetTickCount();
					DWORD thistime;
					while (1) {
						if (xfer.aborted()) {
							result=FS_FILE_USERABORT;
							break;
						}
						BytesRead=0;
						hr=pStream->Read(buf,readSize,&BytesRead);
						if (tryLarge && totalcopied==0 &&
							(FAILED(hr) || (SUCCEEDED(hr) && BytesRead==0 && totalsize>0))) {
							DWORD fallbackSize=driverBuf;
							LockPlugin();
							SAFE_RELEASE(pStream);
							hr=pResources->GetStream(pItemStorageID,
								WPD_RESOURCE_DEFAULT,
								STGM_READ,
								&fallbackSize,
								&pStream);
							UnlockPlugin();
							if (fallbackSize<1024)
								fallbackSize=1024;
							if (fallbackSize>4*1024*1024)
								fallbackSize=4*1024*1024;
							char* smallBuf=(char*)malloc(fallbackSize);
							if (FAILED(hr) || !pStream || !smallBuf) {
								free(smallBuf);
								ObjCacheForget(WRemoteName);
								result=FS_FILE_READERROR;
								break;
							}
							free(buf);
							buf=smallBuf;
							readSize=fallbackSize;
							tryLarge=FALSE;
							BytesRead=0;
							hr=pStream->Read(buf,readSize,&BytesRead);
							if (FAILED(hr)) {
								ObjCacheForget(WRemoteName);
								result=FS_FILE_READERROR;
								break;
							}
							if (BytesRead>0) {
								if (!g_wpdReadFallbackLogged) {
									g_wpdReadFallbackLogged=1;
									WpdTrace("wpd read fallback");
								}
								g_wpdReadChunk=readSize;
							}
						}
						if (SUCCEEDED(hr) && BytesRead>0) {
							DWORD left=BytesRead;
							char* pbuf=buf;
							while (left>0) {
								if (!WriteFile(f,pbuf,left,&BytesWritten,NULL) || BytesWritten==0) {
									result=FS_FILE_WRITEERROR;
									break;
								}
								totalcopied+=BytesWritten;
								pbuf+=BytesWritten;
								left-=BytesWritten;
							}
							if (result==FS_FILE_WRITEERROR)
								break;
							thistime=GetTickCount();
							if (totalsize && (thistime-lasttime)>100) {
								int percent=(int)((totalcopied*100)/totalsize);
								lasttime=thistime;
								err=ProgressCheck(RemoteName,LocalName,percent);
								if (err) {
									result=FS_FILE_USERABORT;
									break;
								}
							}
						} else {
							if (FAILED(hr)) {
								result=FS_FILE_READERROR;
								if (totalcopied==0)
									ObjCacheForget(WRemoteName);
							} else if (BytesRead==0) {
								if (totalsize!=0 && totalcopied!=totalsize)
									result=FS_FILE_READERROR;
								else
									result=FS_FILE_OK;
							}
							break;
						}
					}
					if (ri && result==FS_FILE_OK)  
						if (!(ri->LastWriteTime.dwHighDateTime==FT_NO_TIME_HIGH && ri->LastWriteTime.dwLowDateTime==FT_NO_TIME_HIGH) &&
							!(ri->LastWriteTime.dwHighDateTime==FT_NO_TIME_HIGH && ri->LastWriteTime.dwLowDateTime==FT_NO_TIME_LOW) &&
							!(ri->LastWriteTime.dwHighDateTime>=27846442 && ri->LastWriteTime.dwHighDateTime<=27846660) && //1.1.1980, different time zones
							!(ri->LastWriteTime.dwHighDateTime==0 && ri->LastWriteTime.dwLowDateTime==0))  // only if valid!
								SetFileTime(f,NULL,NULL,&ri->LastWriteTime);
					CloseHandle(f);
					if (result!=FS_FILE_OK)
						DeleteFileT(LocalName);
				} else {
					char line[160];
					_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd get local create fail err=%lu", (unsigned long)GetLastError());
					WpdTrace(line);
					result=FS_FILE_WRITEERROR;
				}
				free(buf);
				LockPlugin();
				TransferEnd(xferDev);
			}
		} else {
			char line[160];
			_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd get stream fail hr=0x%08lX", (unsigned long)hr);
			WpdTrace(line);
		}
	}
	SAFE_RELEASE(pStream);
	SAFE_RELEASE(pResources);
	if (result==FS_FILE_OK && Move) {
		HRESULT hrd=E_FAIL;
		if (pDeviceContent && pItemStorageID)
			hrd=WpdDeleteObject(pDeviceContent, pItemStorageID);
		if (hrd==S_OK) {
			RemoveFullPathFromCache(WRemoteName);
		} else {
			DWORD didx=FindStoredDeviceIndexByPath(WRemoteName);
			BOOL ru=(GetPluginUiLanguage()==1);
			SetWpdLastError(didx, ru ? L"Перемещение" : L"Move", hrd, DecodeWpdHResult(hrd, ru));
			result=FS_FILE_WRITEERROR;
		}
	}
	{
		char line[192];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd get end res=%d copied=%llu/%llu hr=0x%08lX",
			result, (unsigned long long)totalcopied, (unsigned long long)totalsize, (unsigned long)hr);
		WpdTraceAt(result==FS_FILE_OK ? 1 : 0, line);
	}
	if (pItemStorageID)
		CoTaskMemFree(pItemStorageID);
	SAFE_RELEASE(pDeviceContent);
	UnlockPlugin();
	return result;
}

typedef struct _ExtensionMap
{
    LPCWSTR wszExtension;
    const GUID* formatCode;
	const GUID* contentCode;
} ExtensionMap;

static const ExtensionMap rgExtensionMap[] =
{
    { L"aiff",  &WPD_OBJECT_FORMAT_AIFF, &WPD_CONTENT_TYPE_AUDIO },
    { L"wav",   &WPD_OBJECT_FORMAT_WAVE, &WPD_CONTENT_TYPE_AUDIO  },
    { L"mp2",   &WPD_OBJECT_FORMAT_MP2, &WPD_CONTENT_TYPE_AUDIO  },
    { L"mp3",   &WPD_OBJECT_FORMAT_MP3, &WPD_CONTENT_TYPE_AUDIO  },
	{ L"wma",   &WPD_OBJECT_FORMAT_WMA, &WPD_CONTENT_TYPE_AUDIO },
	{ L"au",   &WPD_OBJECT_FORMAT_AUDIBLE, &WPD_CONTENT_TYPE_AUDIO  },
	{ L"aac",   &WPD_OBJECT_FORMAT_AAC, &WPD_CONTENT_TYPE_AUDIO  },
    { L"m4a",   &WPD_OBJECT_FORMAT_AAC, &WPD_CONTENT_TYPE_AUDIO },
	{ L"ogg",   &WPD_OBJECT_FORMAT_OGG, &WPD_CONTENT_TYPE_AUDIO},
	{ L"flac",   &WPD_OBJECT_FORMAT_FLAC, &WPD_CONTENT_TYPE_AUDIO},
	{ L"opus",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_AUDIO},
	{ L"mp4",   &WPD_OBJECT_FORMAT_MP4, &WPD_CONTENT_TYPE_VIDEO },
	{ L"m4v",   &WPD_OBJECT_FORMAT_MP4, &WPD_CONTENT_TYPE_VIDEO },
	{ L"mov",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_VIDEO },
	{ L"mkv",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_VIDEO },
	{ L"webm",  &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_VIDEO },
    { L"avi",   &WPD_OBJECT_FORMAT_AVI, &WPD_CONTENT_TYPE_VIDEO },
    { L"mpeg",  &WPD_OBJECT_FORMAT_MPEG, &WPD_CONTENT_TYPE_VIDEO },
    { L"mpg",   &WPD_OBJECT_FORMAT_MPEG, &WPD_CONTENT_TYPE_VIDEO },
	{ L"3gp",   &WPD_OBJECT_FORMAT_3GP, &WPD_CONTENT_TYPE_VIDEO },
    { L"asf",   &WPD_OBJECT_FORMAT_ASF, &WPD_CONTENT_TYPE_VIDEO },
    { L"wmv",   &WPD_OBJECT_FORMAT_WMV, &WPD_CONTENT_TYPE_VIDEO },  
    { L"dvr-ms",&WPD_OBJECT_FORMAT_ASF, &WPD_CONTENT_TYPE_VIDEO },
    { L"jpg",   &WPD_OBJECT_FORMAT_JFIF, &WPD_CONTENT_TYPE_IMAGE },
    { L"jpe",   &WPD_OBJECT_FORMAT_JFIF, &WPD_CONTENT_TYPE_IMAGE },
    { L"jpeg",  &WPD_OBJECT_FORMAT_JFIF, &WPD_CONTENT_TYPE_IMAGE },
    { L"pcd",   &WPD_OBJECT_FORMAT_PCD, &WPD_CONTENT_TYPE_IMAGE },
    { L"bmp",  &WPD_OBJECT_FORMAT_BMP, &WPD_CONTENT_TYPE_IMAGE },
	{ L"pict",  &WPD_OBJECT_FORMAT_PICT, &WPD_CONTENT_TYPE_IMAGE },
	{ L"gif",  	&WPD_OBJECT_FORMAT_GIF, &WPD_CONTENT_TYPE_IMAGE },
	{ L"png",  	&WPD_OBJECT_FORMAT_PNG, &WPD_CONTENT_TYPE_IMAGE },
    { L"tif",  	&WPD_OBJECT_FORMAT_TIFF, &WPD_CONTENT_TYPE_IMAGE },
	{ L"tiff",  	&WPD_OBJECT_FORMAT_TIFF, &WPD_CONTENT_TYPE_IMAGE },
	{ L"webp",  &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"heic",  &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"heif",  &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"avif",  &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"dng",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"cr2",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"nef",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"arw",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"rw2",   &WPD_OBJECT_FORMAT_UNSPECIFIED, &WPD_CONTENT_TYPE_IMAGE },
	{ L"mpl",   &WPD_OBJECT_FORMAT_MPLPLAYLIST, &WPD_CONTENT_TYPE_PLAYLIST},
	{ L"asx",   &WPD_OBJECT_FORMAT_ASXPLAYLIST, &WPD_CONTENT_TYPE_PLAYLIST},
	{ L"pls",   &WPD_OBJECT_FORMAT_PLSPLAYLIST, &WPD_CONTENT_TYPE_PLAYLIST},
	{ L"m3u",   &WPD_OBJECT_FORMAT_M3UPLAYLIST, &WPD_CONTENT_TYPE_PLAYLIST},
	{ L"doc",   &WPD_OBJECT_FORMAT_MICROSOFT_WORD, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"docx",   &WPD_OBJECT_FORMAT_MICROSOFT_WORD, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"xls",   &WPD_OBJECT_FORMAT_MICROSOFT_EXCEL, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"xlm",   &WPD_OBJECT_FORMAT_MICROSOFT_EXCEL, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"xlsx",   &WPD_OBJECT_FORMAT_MICROSOFT_EXCEL, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"ppt",   &WPD_OBJECT_FORMAT_MICROSOFT_POWERPOINT, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"pptx",   &WPD_OBJECT_FORMAT_MICROSOFT_POWERPOINT, &WPD_CONTENT_TYPE_DOCUMENT},
	{ L"txt",   &WPD_OBJECT_FORMAT_UNSPECIFIED,&WPD_CONTENT_TYPE_DOCUMENT},
	{ L"rtf",   &WPD_OBJECT_FORMAT_UNSPECIFIED,&WPD_CONTENT_TYPE_DOCUMENT},
	{ L"pdf",   &WPD_OBJECT_FORMAT_UNSPECIFIED,&WPD_CONTENT_TYPE_DOCUMENT},
	{ L"epub",  &WPD_OBJECT_FORMAT_UNSPECIFIED,&WPD_CONTENT_TYPE_DOCUMENT},
	{ L"apk",   &WPD_OBJECT_FORMAT_UNSPECIFIED,&WPD_CONTENT_TYPE_GENERIC_FILE}
};

void GetFormatCodeFromFile(WCHAR* pszFile,const GUID** pFormat,const GUID** pContent)
{
    CONST GUID* dwFormatCode = &WPD_OBJECT_FORMAT_UNSPECIFIED;
	CONST GUID* dwContentCode = &WPD_CONTENT_TYPE_GENERIC_FILE;
	WCHAR* p=wcsrchr(pszFile,'\\');
	if (!p)
		p=pszFile;
    WCHAR* pszExtension = wcsrchr(p,'.');
    if (pszExtension)
    {
        if (L'.' == pszExtension[0])
        {
            pszExtension++;
        }
        for (int i = 0; i < ARRAYSIZE(rgExtensionMap); i++)
        {
            //the length of comparison is bounded by strings represented by rgExtensionMap[i].wszExtension             
            if (0 == _wcsicmp(pszExtension, rgExtensionMap[i].wszExtension))
            {
                dwFormatCode = rgExtensionMap[i].formatCode;
				dwContentCode = rgExtensionMap[i].contentCode;
                break;
            }
        }
    }
    *pFormat=dwFormatCode;
	*pContent=dwContentCode;
}

int __stdcall FsPutFileW(WCHAR* LocalName,WCHAR* RemoteName,int CopyFlags)
{
	WCHAR* unknown=L"unknown";
	int err;
	BOOL OverWrite,Resume,Move;
	int retval=FS_FILE_WRITEERROR;

	OverWrite=CopyFlags & FS_COPYFLAGS_OVERWRITE;
	Resume=CopyFlags & FS_COPYFLAGS_RESUME;
	Move=CopyFlags & FS_COPYFLAGS_MOVE;
	
	if (RemoteName[0]!='\\')
		return FS_FILE_NOTFOUND;
	if (Resume)
		return FS_FILE_NOTSUPPORTED;

	err=ProgressProcT(PluginNumber,LocalName,RemoteName,0);
	if (err)
		return FS_FILE_USERABORT;
	
	ComApartmentGuard comApt;
	if (!comApt.ok())
		return FS_FILE_READERROR;
	if (!InitFunctionsIfNeeded(TRUE))
		return FS_FILE_READERROR;

	WCHAR WLocalName[wdirtypemax],*p;
	WCHAR WRemoteName[wdirtypemax];
	wcslcpy(WLocalName,LocalName,wdirtypemax);
	wcslcpy(WRemoteName,RemoteName,wdirtypemax);
	{
		WCHAR dev[MAX_PATH];
		const WCHAR* rp=WRemoteName[0]=='\\' ? WRemoteName+1 : WRemoteName;
		wcslcpy(dev, rp, MAX_PATH);
		WCHAR* sl=wcschr(dev, '\\');
		WCHAR rel[wdirtypemax]=L"";
		if (sl) {
			sl[0]=0;
			wcslcpy(rel, sl+1, wdirtypemax);
		}
		if (AppleMdIsDeviceName(dev)) {
			int r=AppleMdPutFile(dev, rel, WLocalName, OverWrite);
			if (r==FS_FILE_OK && Move)
				DeleteFileT(WLocalName);
			return r;
		}
	}
	LockPlugin();
	TransferScope xfer(FindStoredDeviceByPath(RemoteName));
	p=wcsrchr(WRemoteName,'\\');
	int result=FS_FILE_READERROR;
	ULONGLONG totalsize=0;
	ULONGLONG totalcopied=0;
	if (p) {
		p[0]=0;
		p++;
		IEnumPortableDeviceObjectIDs* pEnumObjectIDs=NULL;
		IPortableDeviceProperties* pProperties=NULL;
		IPortableDeviceContent* pDeviceContent=NULL;
		LPWSTR pStorageID=NULL;
		LPWSTR pItemStorageID=NULL;
		HRESULT hr = GetFolderIDFromPathName(WRemoteName,&pEnumObjectIDs,&pProperties,&pDeviceContent,&pStorageID);
		if (FAILED(hr)) {
			char line[320], rem8[180];
			WpdStrUtf8(WRemoteName, rem8, sizeof(rem8));
			_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put folder fail hr=0x%08lX dir=%s", (unsigned long)hr, rem8);
			WpdTrace(line);
		}
		if (SUCCEEDED(hr)) {
			// Make sure that there isn't already a file with that name!
			WCHAR partName[wdirtypemax];
			LPWSTR pPartStorageID=NULL;
			partName[0]=0;
			if (swprintf_s(partName, countof(partName), L"%s.part", p)<0)
				partName[0]=0;
			/* Same pass: a failed rename leaves name.part after the target is gone. A second listing would walk the folder again. */
			int i=NameExistsInEnum(pEnumObjectIDs,p,pProperties,&pItemStorageID, partName[0] ? partName : NULL, &pPartStorageID);
			{
				char line[320], name8[160];
				WpdStrUtf8(p, name8, sizeof(name8));
				_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put start overwrite=%d move=%d exists=%d name=%s",
					OverWrite ? 1 : 0, Move ? 1 : 0, i, name8);
				WpdTraceAt(1, line);
			}
			if (i==1 && OverWrite && partName[0]) {
				char line[320], name8[160], old8[64];
				WpdStrUtf8(p, name8, sizeof(name8));
				WpdStrUtf8(pItemStorageID, old8, sizeof(old8));
				_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put overwrite start name=%s oldId=%s", name8, old8);
				WpdTraceAt(1, line);
			}
			if (pPartStorageID && (i==2 || (i==1 && !OverWrite))) {
				CoTaskMemFree(pPartStorageID);
				pPartStorageID=NULL;
			}
			SAFE_RELEASE(pEnumObjectIDs);
			SAFE_RELEASE(pProperties);
			if (i==2)  // a folder?
				result=FS_FILE_WRITEERROR;
			else if (i==1 && !OverWrite)
					result=FS_FILE_EXISTS;
			else {
				HANDLE f=CreateFileT(LocalName,GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
				if (f==INVALID_HANDLE_VALUE) {
					char line[160];
					_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put local open fail err=%lu", (unsigned long)GetLastError());
					WpdTrace(line);
					result=FS_FILE_READERROR;
					if (pPartStorageID) {
						CoTaskMemFree(pPartStorageID);
						pPartStorageID=NULL;
					}
				} else {
					BOOL isOverwrite=(i==1 && OverWrite && partName[0]!=0);
					/* Overwrite writes to name.part, so the old one has to go first. The original file is still there. */
					if (pPartStorageID && isOverwrite) {
						HRESULT hrOldPart=WpdDeleteObject(pDeviceContent, pPartStorageID);
						char line[256], part8[128];
						WpdStrUtf8(partName, part8, sizeof(part8));
						_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put stale part del hr=0x%08lX name=%s", (unsigned long)hrOldPart, part8);
						WpdTraceAt(FAILED(hrOldPart) ? 0 : 1, line);
						CoTaskMemFree(pPartStorageID);
						pPartStorageID=NULL;
					}
					LPCWSTR uploadName=isOverwrite ? partName : p;
					hr=S_OK;
					if (SUCCEEDED(hr)) {
						IPortableDeviceValues* pValues;
						hr = CoCreateInstance(CLSID_PortableDeviceValues,NULL,
							CLSCTX_INPROC_SERVER,IID_IPortableDeviceValues,(VOID**) &pValues);
						if (SUCCEEDED(hr)) {
							DWORD SizeHigh=0;
							DWORD SizeLow=GetFileSize(f,&SizeHigh);
							totalsize=MakeU64(SizeLow, SizeHigh);
							IStream* pStream=NULL;
							CONST GUID* pFormat=NULL;
							CONST GUID* pContent=NULL;
							AlbumArtBlob* pPreviewImage=NULL;
							GetFormatCodeFromFile(RemoteName,&pFormat,&pContent);
							if (pFormat)
								pValues->SetGuidValue(WPD_OBJECT_FORMAT,*pFormat);
							if (pContent)
								pValues->SetGuidValue(WPD_OBJECT_CONTENT_TYPE,*pContent);
							pValues->SetStringValue(WPD_OBJECT_PARENT_ID,pStorageID);
							pValues->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME,uploadName);
							// pValues->SetStringValue(WPD_OBJECT_NAME,p);   // set it to title instead for music!
							// set size
							PROPVARIANT pv1 = {0};
							PropVariantInit(&pv1);
							pv1.vt = VT_UI8;
							pv1.uhVal.QuadPart=totalsize;
							pValues->SetValue(WPD_OBJECT_SIZE,&pv1);
							
							// set date
							FILETIME filetime;
							SYSTEMTIME systime;
							PROPVARIANT pv = {0};
							PropVariantInit(&pv);
							pv.vt = VT_DATE;
							GetFileTime(f,NULL,NULL,&filetime);
							int LocalTime=UseLocalTime(RemoteName);
							if (LocalTime==2) {
								SYSTEMTIME systime1;
								FileTimeToSystemTime(&filetime,&systime1);
								SystemTimeToTzSpecificLocalTime(NULL,&systime1,&systime);
							} else if (LocalTime==1) {
								FILETIME ftime;
								FileTimeToLocalFileTime(&filetime,&ftime);
								FileTimeToSystemTime(&ftime,&systime);
							} else {
								FileTimeToSystemTime(&filetime,&systime);
							}

							SystemTimeToVariantTime(&systime,&pv.date);
							pValues->SetValue(WPD_OBJECT_DATE_MODIFIED,&pv);
							if (!OverWrite)
								pValues->SetValue(WPD_OBJECT_DATE_CREATED,&pv);
							pValues->SetValue(WPD_MEDIA_LAST_ACCESSED_TIME,&pv);
							pValues->SetValue(WPD_OBJECT_DATE_AUTHORED,&pv);
							
							hr = GetFileMetadata(WLocalName, pValues,pContent,&pPreviewImage);
							if (!SUCCEEDED(hr)) {
								pValues->SetStringValue(WPD_OBJECT_NAME,uploadName);
								if (pFormat!=&WPD_OBJECT_FORMAT_UNSPECIFIED) {
									WCHAR *p1,*p2,*p3;
									WCHAR *pTitle=NULL;
									WCHAR *pAuthor=NULL;
									p1=wcsrchr(p,'\\');
									if (p1) p1++; else p1=p;
									p3=wcsrchr(p1,'.');   // remove extension
									if (p3)
										p3[0]=0;
									p2=wcsstr(p,L" - ");
									if (p2) {
										p2[0]=0;
										pTitle=wstrnew(p2+3);
										pAuthor=wstrnew(p1);
										p2[0]=' ';
									} else {   // just the title
										pTitle=wstrnew(p1);
										pAuthor=wstrnew(L"unknown");
									}
									pValues->SetStringValue(WPD_MEDIA_TITLE,pTitle);
									pValues->SetStringValue(WPD_MEDIA_ARTIST,pAuthor);
									CoTaskMemFree(pTitle);
									CoTaskMemFree(pAuthor);
									// use current date as album title!
									WCHAR buf[16];
									SYSTEMTIME systime;
									GetLocalTime(&systime);
									swprintf(buf,15,L"%04u%02u%02u",systime.wYear,systime.wMonth,systime.wDay);
									pValues->SetStringValue(WPD_MUSIC_ALBUM,buf);
									if (p3)
										p3[0]='.';  // restore extension
								}
							}

							// Now copy the actual data
							DWORD OptimalBufferSize=32768;
							hr = pDeviceContent->CreateObjectWithPropertiesAndData(pValues,&pStream,&OptimalBufferSize,NULL);
							if (SUCCEEDED(hr) && pStream) {
								RemoveFullPathFromCache(RemoteName);
								if (OptimalBufferSize<1024)
									OptimalBufferSize=1024;
								char* buf=(char*)malloc(OptimalBufferSize);
								DWORD xferDev=FindStoredDeviceIndexByPath(RemoteName);
								if (!buf) {
									result=FS_FILE_READERROR;
								} else {
									TransferBegin(xferDev);
									UnlockPlugin();
									DWORD BytesRead,BytesWritten;
									DWORD lasttime=GetTickCount();
									DWORD thistime;
									while (1) {
										if (xfer.aborted()) {
											result=FS_FILE_USERABORT;
											break;
										}
										if (ReadFile(f,buf,OptimalBufferSize,&BytesRead,NULL) && BytesRead>0) {
											DWORD left=BytesRead;
											char* pbuf=buf;
											while (left>0) {
												hr=pStream->Write(pbuf,left,&BytesWritten);
												if (!SUCCEEDED(hr) || BytesWritten==0) {
													result=FS_FILE_WRITEERROR;
													break;
												}
												totalcopied+=BytesWritten;
												pbuf+=BytesWritten;
												left-=BytesWritten;
											}
											if (result==FS_FILE_WRITEERROR)
												break;
											thistime=GetTickCount();
											if (totalsize && (thistime-lasttime)>100) {
												int percent=(int)((totalcopied*100)/totalsize);
												lasttime=thistime;
												err=ProgressCheck(LocalName,RemoteName,percent);
												if (err) {
													result=FS_FILE_USERABORT;
													break;
												}
											}
										} else {
											if (BytesRead==0) {
												if (totalsize!=0 && totalcopied!=totalsize)
													result=FS_FILE_WRITEERROR;
												else
													result=FS_FILE_OK;
											}
											break;
										}
									}
									free(buf);
									LockPlugin();
									TransferEnd(xferDev);
								}
								if (result==FS_FILE_OK) {
									HRESULT hrCommit=pStream->Commit(STGC_DEFAULT);
									if (FAILED(hrCommit)) {
										hr=hrCommit;
										result=FS_FILE_WRITEERROR;
										char line[256], name8[128];
										WpdStrUtf8(uploadName, name8, sizeof(name8));
										_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put commit fail hr=0x%08lX copied=%llu/%llu name=%s",
											(unsigned long)hrCommit, (unsigned long long)totalcopied, (unsigned long long)totalsize, name8);
										WpdTrace(line);
									} else if (isOverwrite) {
										char line[256], name8[128];
										WpdStrUtf8(uploadName, name8, sizeof(name8));
										_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put commit ok copied=%llu/%llu name=%s",
											(unsigned long long)totalcopied, (unsigned long long)totalsize, name8);
										WpdTraceAt(1, line);
									}
								} else if (result!=FS_FILE_USERABORT) {
									char line[256], name8[128];
									WpdStrUtf8(uploadName, name8, sizeof(name8));
									_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put xfer fail res=%d hr=0x%08lX copied=%llu/%llu name=%s",
										result, (unsigned long)hr, (unsigned long long)totalcopied, (unsigned long long)totalsize, name8);
									WpdTrace(line);
								}
								if (result!=FS_FILE_OK && result!=FS_FILE_USERABORT) {
									BOOL ru=(GetPluginUiLanguage()==1);
									SetWpdLastError(xferDev, ru ? L"Загрузка файла" : L"Upload", (DWORD)hr, DecodeWpdHResult(hr, ru));
								}
								IPortableDeviceDataStream* pResultingStream=NULL;
								LPWSTR NewId=NULL;
								if (pStream) {
									HRESULT hrQi=pStream->QueryInterface(IID_IPortableDeviceDataStream,(void**)&pResultingStream);
									HRESULT hrId=E_FAIL;
									if (SUCCEEDED(hrQi) && pResultingStream) {
										hrId=pResultingStream->GetObjectID(&NewId);
										SAFE_RELEASE(pResultingStream);
									}
									if (result==FS_FILE_OK && (!NewId || FAILED(hrId))) {
										char line[192];
										_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put getObjectID fail qi=0x%08lX idhr=0x%08lX hasId=%d",
											(unsigned long)hrQi, (unsigned long)hrId, NewId ? 1 : 0);
										WpdTrace(line);
									} else if (isOverwrite && NewId) {
										char line[192], id8[64];
										WpdStrUtf8(NewId, id8, sizeof(id8));
										_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put newId=%s", id8);
										WpdTraceAt(1, line);
									}
								}
								if (result!=FS_FILE_OK) {
									SAFE_RELEASE(pStream);
									if (NewId) {
										HRESULT hrClean=WpdDeleteObject(pDeviceContent, NewId);
										char line[192], id8[64];
										WpdStrUtf8(NewId, id8, sizeof(id8));
										_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put cleanup part hr=0x%08lX id=%s", (unsigned long)hrClean, id8);
										WpdTrace(line);
										CoTaskMemFree(NewId);
										NewId=NULL;
									}
								}
								IPortableDeviceValues* spResInfo=NULL;
								DWORD cnt=0;
								UINT PreviewImageWidth=0;
								UINT PreviewImageHeight=0;
								IPortableDeviceKeyCollection* pKeys=NULL;
								IPortableDeviceResources* pResources=NULL;
								if (result!=FS_FILE_OK || !pPreviewImage || !GdiPlusInitialize()) {
									SAFE_RELEASE(pStream);
								} else {
									HRESULT hr2=S_OK;
									CONST GUID* imgtype=NULL;
									if (_wcsicmp(pPreviewImage->mime,L"image/jpeg")==0) {
										imgtype=&WPD_OBJECT_FORMAT_JFIF;										
									} else if (_wcsicmp(pPreviewImage->mime,L"image/png")==0) {
										imgtype=&WPD_OBJECT_FORMAT_PNG;
									} else if (_wcsicmp(pPreviewImage->mime,L"image/gif")==0) {
										imgtype=&WPD_OBJECT_FORMAT_GIF;
									} else if (_wcsicmp(pPreviewImage->mime,L"image/bmp")==0) {
										imgtype=&WPD_OBJECT_FORMAT_BMP;
									} else
										hr2=E_FAIL;

									int err=0;
									SAFE_RELEASE(pStream);
									if (!NewId && err==0) {
										hr2=E_FAIL;
										err=2;
									}
									if (SUCCEEDED(hr2)) {
										hr2=pDeviceContent->Transfer(&pResources);
									} else if (err==0)
										err=3;
									if (SUCCEEDED(hr2)) {
										hr2=pResources->GetSupportedResources(NewId,&pKeys);
									} else if (err==0)
										err=4;
									if (SUCCEEDED(hr2)) {
										hr2=pKeys->GetCount(&cnt);
									} else if (err==0)
										err=5;
									BOOL preview=false;
									char supportedformats[128];
									supportedformats[0]=0;
									if (SUCCEEDED(hr2) && cnt>0) {
										for (DWORD dw=0;dw<cnt;dw++) {
											PROPERTYKEY pKey;
											hr2=pKeys->GetAt(dw,&pKey);
											if (SUCCEEDED(hr2)) {
												if (IsEqualPropertyKey(WPD_RESOURCE_ALBUM_ART,pKey)) {
													preview=true;
													break;
												} else if (IsEqualPropertyKey(WPD_RESOURCE_DEFAULT,pKey)) {
													strcat_s(supportedformats,128,"data ");
												} else if (IsEqualPropertyKey(WPD_RESOURCE_THUMBNAIL,pKey)) {
													strcat_s(supportedformats,128,"thumb ");
												} else if (IsEqualPropertyKey(WPD_RESOURCE_ICON,pKey)) {
													strcat_s(supportedformats,128,"icon ");
												} else if (IsEqualPropertyKey(WPD_RESOURCE_BRANDING_ART,pKey)) {
													strcat_s(supportedformats,128,"logo ");
												} else if (IsEqualPropertyKey(WPD_RESOURCE_GENERIC,pKey)) {
													strcat_s(supportedformats,128,"generic ");
												}
											}
										}
									}											

									if (preview) {
										HANDLE DataHandle=GlobalAlloc(GMEM_MOVEABLE,pPreviewImage->len);
										if (DataHandle) {
											IStream* fDataStream=NULL;
											char* p=(char*)GlobalLock(DataHandle);
											memcpy(p,pPreviewImage->data,pPreviewImage->len);
											GlobalUnlock(DataHandle);
											if (SUCCEEDED(CreateStreamOnHGlobal(DataHandle,TRUE,&fDataStream)) && fDataStream) {
												Gdiplus::GpImage* GdiplusImage;
												int err=Gdiplus::DllExports::GdipLoadImageFromStream(fDataStream,&GdiplusImage);
												if (err==0) {
													if (Gdiplus::DllExports::GdipGetImageWidth(GdiplusImage,&PreviewImageWidth)!=0)
														PreviewImageWidth=0;
													if (Gdiplus::DllExports::GdipGetImageHeight(GdiplusImage,&PreviewImageHeight)!=0)
														PreviewImageHeight=0;
													 Gdiplus::DllExports::GdipDisposeImage(GdiplusImage);
												}
												SAFE_RELEASE(fDataStream);
											} else
												GlobalFree(DataHandle);
										}
									} else if (err==0)
										err=6;

									if (PreviewImageWidth>0 && PreviewImageHeight>0)
										hr2=CoCreateInstance(CLSID_PortableDeviceValues, NULL, CLSCTX_INPROC_SERVER, IID_IPortableDeviceValues, (VOID**)&spResInfo);
									else {
										hr2=E_FAIL;
										if (err==0)
											err=7;
									}
									if (SUCCEEDED(hr2))
										hr2 = spResInfo->SetStringValue(WPD_OBJECT_ID, NewId);
									 else if (err==0)
										err=8;
									if (SUCCEEDED(hr2))
										hr2 = spResInfo->SetKeyValue(WPD_RESOURCE_ATTRIBUTE_RESOURCE_KEY,WPD_RESOURCE_ALBUM_ART);
									else if (err==0)
										err=9;
									if (SUCCEEDED(hr2))
										hr2 = spResInfo->SetSignedLargeIntegerValue(WPD_RESOURCE_ATTRIBUTE_TOTAL_SIZE,pPreviewImage->len);
									else if (err==0)
										err=10;
									if (SUCCEEDED(hr2))
										hr2 = spResInfo->SetGuidValue(WPD_RESOURCE_ATTRIBUTE_FORMAT,*imgtype);
									else if (err==0)
										err=11;
									if (SUCCEEDED(hr2))
										hr2 = spResInfo->SetSignedLargeIntegerValue(WPD_MEDIA_WIDTH,PreviewImageWidth);
									else if (err==0)
										err=12;
									if (SUCCEEDED(hr2))
										hr2 = spResInfo->SetSignedLargeIntegerValue(WPD_MEDIA_HEIGHT,PreviewImageHeight);
									else if (err==0)
										err=13;
									if (SUCCEEDED(hr2))
										hr2=pResources->CreateResource(spResInfo,&pStream,&OptimalBufferSize,NULL);
									else if (err==0)
										err=14;
									if (SUCCEEDED(hr2)) {
										DWORD BytesWritten;
										hr2=pStream->Write(pPreviewImage->data,pPreviewImage->len,&BytesWritten);
										if (!SUCCEEDED(hr2))
											err=16;
										HRESULT hr3=pStream->Commit(STGC_DEFAULT);
										if (!SUCCEEDED(hr3) && err==0) {
											hr2=hr3;
											err=17;
										}
										SAFE_RELEASE(pStream);
									} else if (err==0)
										err=15;
									if (err) {
										char errbuf[256];
										if (err==1)
											LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,"Unknown album art, skipped.");
										else if (err==6) {
											strcpy_s(errbuf,sizeof(errbuf),"Album art skipped (not supported by this device). Supported streams: ");
											strcat_s(errbuf,sizeof(errbuf),supportedformats);
											LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,errbuf);
										} else if (err==7)
											LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,"GDI+: Could not load image to determine the size.");
										else {
											sprintf_s(errbuf,sizeof(errbuf),"Error copying album image in function %d: %x",err,hr2);
											LogProc(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,errbuf);
										}
									}
								}
								SAFE_RELEASE(spResInfo);
								SAFE_RELEASE(pKeys);
								SAFE_RELEASE(pResources);
								SAFE_RELEASE(pStream);
								if (result==FS_FILE_OK && isOverwrite) {
									HRESULT hrDel=pItemStorageID ? WpdDeleteObject(pDeviceContent, pItemStorageID) : E_FAIL;
									if (hrDel==S_OK && NewId) {
										BOOL renamed=FALSE;
										HRESULT hrRen=E_FAIL;
										IPortableDeviceProperties* pProps=NULL;
										HRESULT hrProps=pDeviceContent->Properties(&pProps);
										if (SUCCEEDED(hrProps) && pProps) {
											IPortableDeviceValues* pRen=NULL;
											if (SUCCEEDED(CoCreateInstance(CLSID_PortableDeviceValues, NULL, CLSCTX_INPROC_SERVER, IID_IPortableDeviceValues, (void**)&pRen))) {
												IPortableDeviceValues* pRenRes=NULL;
												HRESULT hrOrig=E_FAIL, hrName=E_FAIL;
												char line[256], id8[64];
												pRen->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, p);
												pRen->SetStringValue(WPD_OBJECT_NAME, p);
												HRESULT hrRen1=pProps->SetValues(NewId, pRen, &pRenRes);
												if (hrRen1!=S_OK && pRenRes) {
													pRenRes->GetErrorValue(WPD_OBJECT_ORIGINAL_FILE_NAME, &hrOrig);
													pRenRes->GetErrorValue(WPD_OBJECT_NAME, &hrName);
												}
												SAFE_RELEASE(pRenRes);
												WpdStrUtf8(NewId, id8, sizeof(id8));
												if (WpdOrigNameSet(hrRen1, hrOrig)) {
													renamed=TRUE;
												} else {
													_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put rename1 hr=0x%08lX orig=0x%08lX name=0x%08lX id=%s",
														(unsigned long)hrRen1, (unsigned long)hrOrig, (unsigned long)hrName, id8);
													WpdTraceAt(1, line);
													hrRen=hrRen1;
													pRen->Clear();
													pRen->SetStringValue(WPD_OBJECT_ORIGINAL_FILE_NAME, p);
													hrOrig=E_FAIL;
													HRESULT hrRen2=pProps->SetValues(NewId, pRen, &pRenRes);
													if (hrRen2!=S_OK && pRenRes)
														pRenRes->GetErrorValue(WPD_OBJECT_ORIGINAL_FILE_NAME, &hrOrig);
													SAFE_RELEASE(pRenRes);
													if (WpdOrigNameSet(hrRen2, hrOrig)) {
														renamed=TRUE;
													} else {
														hrRen=hrRen2;
														_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put rename2 hr=0x%08lX orig=0x%08lX id=%s",
															(unsigned long)hrRen2, (unsigned long)hrOrig, id8);
														WpdTrace(line);
													}
												}
												SAFE_RELEASE(pRen);
											}
											SAFE_RELEASE(pProps);
										} else {
											hrRen=FAILED(hrProps) ? hrProps : E_FAIL;
											char line[192], id8[64];
											WpdStrUtf8(NewId, id8, sizeof(id8));
											_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put props fail hr=0x%08lX id=%s", (unsigned long)hrProps, id8);
											WpdTrace(line);
										}
										if (renamed) {
											char line[256], name8[128], id8[64];
											WpdStrUtf8(p, name8, sizeof(name8));
											WpdStrUtf8(NewId, id8, sizeof(id8));
											_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put rename ok name=%s id=%s", name8, id8);
											WpdTraceAt(1, line);
										} else {
											WpdReportPartLeft(xferDev, partName, hrRen);
											result=FS_FILE_WRITEERROR;
										}
										RemoveFullPathFromCache(RemoteName);
									} else {
										char line[192];
										_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put overwrite fail hrDel=0x%08lX hasNewId=%d",
											(unsigned long)hrDel, NewId ? 1 : 0);
										WpdTrace(line);
										if (hrDel!=S_OK && NewId) {
											HRESULT hrClean=WpdDeleteObject(pDeviceContent, NewId);
											_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put overwrite cleanup part hr=0x%08lX", (unsigned long)hrClean);
											WpdTrace(line);
										} else if (hrDel==S_OK)
											WpdReportPartLeft(xferDev, partName, E_FAIL);
										result=FS_FILE_WRITEERROR;
									}
								}
								if (NewId)
									CoTaskMemFree(NewId);

/* Doesn't work, returns access denied
								// set date again after copying!
								IEnumPortableDeviceObjectIDs* pEnumObjectIDs2=NULL;
								IPortableDeviceProperties* pProperties2=NULL;
								LPWSTR pItemStorageID2=NULL;
								HRESULT hr = GetFolderIDFromPathName(WRemoteName,&pEnumObjectIDs2,&pProperties2,NULL,NULL);
								if (SUCCEEDED(hr)) {
									// Find the file/folder with this name!
									int i=NameExistsInEnum(pEnumObjectIDs2,p,pProperties2,&pItemStorageID2);
									if (i>=0 && pItemStorageID2) {
										PROPVARIANT pv = {0};
										PropVariantInit(&pv);
										pv.vt = VT_DATE;
										SystemTimeToVariantTime(&systime,&pv.date);
										pValues->SetValue(WPD_OBJECT_DATE_MODIFIED,&pv);
										pValues->SetValue(WPD_OBJECT_DATE_CREATED,&pv);
										IPortableDeviceValues* pValues2=NULL;
										hr=pProperties2->SetValues(pItemStorageID2,pValues,&pValues2);
										HRESULT res2=0;
										if (!SUCCEEDED(hr))
											MessageBeep(0);
										else {
											pValues2->GetErrorValue(WPD_OBJECT_DATE_MODIFIED,&res2);
											pValues2->GetErrorValue(WPD_OBJECT_DATE_CREATED,&res2);
										}
										PropVariantClear(&pv);
										CoTaskMemFree(pItemStorageID2);
									}
									SAFE_RELEASE(pEnumObjectIDs2);
									SAFE_RELEASE(pProperties2);
								}
*/
							} else {
								char line[256], name8[128];
								WpdStrUtf8(uploadName, name8, sizeof(name8));
								_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put create fail hr=0x%08lX size=%llu name=%s",
									(unsigned long)hr, (unsigned long long)totalsize, name8);
								WpdTrace(line);
								SAFE_RELEASE(pStream);
								result=FS_FILE_WRITEERROR;
							}
							CloseHandle(f);
							PropVariantClear(&pv);
							if (pPreviewImage)
								FreeAlbumArt(pPreviewImage);
							pPreviewImage=NULL;
						} else
							CloseHandle(f);
						SAFE_RELEASE(pValues);
					} else
						CloseHandle(f);
				}
			}
			if (pPartStorageID) {
				/* shortcut: a user file named x.part is removed after x is written, keep both when a leftover can be told from a real file. */
				if (result==FS_FILE_OK) {
					HRESULT hrOldPart=WpdDeleteObject(pDeviceContent, pPartStorageID);
					char line[256], part8[128];
					WpdStrUtf8(partName, part8, sizeof(part8));
					_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put stale part del hr=0x%08lX name=%s", (unsigned long)hrOldPart, part8);
					WpdTraceAt(FAILED(hrOldPart) ? 0 : 1, line);
				}
				CoTaskMemFree(pPartStorageID);
				pPartStorageID=NULL;
			}
			if (pItemStorageID)
				CoTaskMemFree(pItemStorageID);
			if (pStorageID)
				CoTaskMemFree(pStorageID);
			SAFE_RELEASE(pDeviceContent);
			SAFE_RELEASE(pEnumObjectIDs);
			SAFE_RELEASE(pProperties);
		}
	}
	UnlockPlugin();
	{
		char line[192];
		_snprintf_s(line, sizeof(line), _TRUNCATE, "wpd put end res=%d copied=%llu/%llu",
			result, (unsigned long long)totalcopied, (unsigned long long)totalsize);
		WpdTraceAt(result==FS_FILE_OK ? 1 : 0, line);
	}
	if (result==FS_FILE_OK && Move)
		DeleteFileT(WLocalName);
	return result;
}


BOOL WpdFillDeviceInfo(LPCWSTR remoteName, PluginDeviceInfo* info, BOOL activeDiagnose)
{
	if (!info)
		return FALSE;
	info->hasConnectionInfo=TRUE;
	info->isApple=FALSE;
	info->isDiagnose=activeDiagnose;
	info->androidAccessMode=-1;
	info->androidOpenHr=S_OK;

	LockPlugin();
	DWORD idx=FindStoredDeviceIndexByPath(remoteName);
	IPortableDevice* existing=(idx!=(DWORD)-1 && StoredDevices) ? StoredDevices[idx] : NULL;
	if (existing) {
		IPortableDeviceCapabilities* caps=NULL;
		HRESULT hrPing=existing->Capabilities(&caps);
		if (SUCCEEDED(hrPing) && caps) {
			caps->Release();
			if (StoredDeviceDiag) {
				StoredDeviceDiag[idx].lastOpenHr=S_OK;
				if (StoredDeviceDiag[idx].accessMode==0)
					StoredDeviceDiag[idx].accessMode=1;
			}
		} else if (FAILED(hrPing) && StoredDeviceDiag) {
			StoredDeviceDiag[idx].lastOpenHr=hrPing;
			StoredDeviceDiag[idx].accessMode=0;
		}
	}
	WCHAR pnpId[512]=L"";
	if (!existing && activeDiagnose && idx!=(DWORD)-1 && StoredPnpDeviceIDs && StoredPnpDeviceIDs[idx])
		wcslcpy(pnpId, StoredPnpDeviceIDs[idx], countof(pnpId));
	UnlockPlugin();

	if (pnpId[0]) {
		IPortableDevice* dev=NULL;
		HRESULT hr=OpenWpdDevice(pnpId, &dev, idx);
		LockPlugin();
		if (SUCCEEDED(hr) && dev) {
			if (StoredDevices && !StoredDevices[idx])
				StoredDevices[idx]=dev;
			else
				SAFE_RELEASE(dev);
		}
		UnlockPlugin();
	}

	LockPlugin();
	if (idx!=(DWORD)-1 && StoredDeviceDiag) {
		info->androidAccessMode=StoredDeviceDiag[idx].accessMode;
		info->androidOpenHr=StoredDeviceDiag[idx].lastOpenHr;
		wcslcpy(info->lastErrorOp, StoredDeviceDiag[idx].lastErrorOp, countof(info->lastErrorOp));
		wcslcpy(info->lastErrorTime, StoredDeviceDiag[idx].lastErrorTime, countof(info->lastErrorTime));
		info->lastErrorCode=StoredDeviceDiag[idx].lastErrorCode;
		wcslcpy(info->lastErrorMsg, StoredDeviceDiag[idx].lastErrorMsg, countof(info->lastErrorMsg));
	}
	UnlockPlugin();

	int lang=GetPluginUiLanguage();
	BOOL ru=(lang==1);
	if (info->androidAccessMode==1) {
		wcslcpy(info->androidUsbMode, ru ? L"MTP (чтение/запись)" : L"MTP (read/write)", countof(info->androidUsbMode));
	} else if (info->androidAccessMode==2) {
		wcslcpy(info->androidUsbMode, ru ? L"MTP (только чтение)" : L"MTP (read-only)", countof(info->androidUsbMode));
	} else if (info->androidAccessMode==0) {
		if (info->androidOpenHr==E_ACCESSDENIED || info->androidOpenHr==HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED))
			wcslcpy(info->androidUsbMode, ru ? L"открытие не удалось (похоже на «Только зарядка» или блокировку экрана)"
			                                 : L"open failed (likely Charging only or screen locked)", countof(info->androidUsbMode));
		else if (info->androidOpenHr==HRESULT_FROM_WIN32(ERROR_BUSY) || info->androidOpenHr==HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION))
			wcslcpy(info->androidUsbMode, ru ? L"открытие не удалось (занято другим приложением)"
			                                 : L"open failed (in use by another application)", countof(info->androidUsbMode));
		else
			wcslcpy(info->androidUsbMode, ru ? L"открытие не удалось" : L"open failed", countof(info->androidUsbMode));
	} else {
		wcslcpy(info->androidUsbMode, ru ? L"н/д" : L"n/a", countof(info->androidUsbMode));
	}
	return TRUE;
}
int __stdcall FsExecuteFileW(HWND MainWin,WCHAR* RemoteName,WCHAR* Verb)
{
	if (RemoteName[0]!='\\')
		return FS_EXEC_ERROR;
	
	if (_wcsicmp(Verb,L"open")==0) {
		return FS_EXEC_YOURSELF;
	} else if (_wcsicmp(Verb,L"properties")==0) {
		if (RemoteName[1]==0) {
			ShowPluginAboutDialog(hInst, MainWin);
			return FS_EXEC_OK;
		}
		WCHAR* p=wcschr(RemoteName+1,'\\');
		if (p==NULL || p[1]==0) {
			ShowDevicePropertiesDialog(hInst, MainWin, RemoteName);
			return FS_EXEC_OK;
		}
		return FS_EXEC_YOURSELF;
	} else if (_wcsnicmp(Verb,L"quote ",6)==0) {
		WCHAR* cmd=Verb+6;
		while (*cmd==' ')
			cmd++;
		if (_wcsicmp(cmd,L"refresh")==0 || _wcsicmp(cmd,L"reconnect")==0) {
			AppleMdResetSessions();
			DeviceEventReceived=true;
			InterlockedExchange(&g_cacheDirty,0);
			LogProcT(PluginNumber,MSGTYPE_OPERATIONCOMPLETE,L"REFRESH");
			return FS_EXEC_OK;
		}
		if (_wcsicmp(cmd,L"eject")==0) {
			LockPlugin();
			PWSTR pnp=FindPnpIdByPath(RemoteName);
			IPortableDevice* dev=FindStoredDeviceByPath(RemoteName);
			WCHAR pnpCopy[512]=L"";
			if (pnp)
				wcslcpy(pnpCopy,pnp,512);
			if (dev)
				dev->Close();
			UnlockPlugin();
			BOOL ok=EjectWpdDevice(pnpCopy[0]?pnpCopy:NULL);
			DeviceEventReceived=true;
			if (!ok)
				LogProcT(PluginNumber,MSGTYPE_IMPORTANTERROR,
					GetPluginUiLanguage()==1
						? L"Извлечь не удалось. Закройте Проводник / Связь с телефоном и повторите."
						: L"Eject failed. Close Explorer/Phone Link and retry.");
			else
				LogProcT(PluginNumber,MSGTYPE_DISCONNECT,L"EJECT");
			return ok?FS_EXEC_OK:FS_EXEC_ERROR;
		}
		if (_wcsicmp(cmd,L"info")==0) {
			ShowDeviceInfoBox(MainWin, RemoteName);
			return FS_EXEC_OK;
		}
		if (_wcsicmp(cmd,L"diagnose")==0) {
			ShowDeviceDiagnoseBox(MainWin, RemoteName);
			return FS_EXEC_OK;
		}
		MessageBoxW(MainWin,
			GetPluginUiLanguage()==1
				? L"Команды: quote refresh | quote eject | quote info | quote diagnose | quote reconnect"
				: L"Supported: quote refresh | quote eject | quote info | quote diagnose | quote reconnect",
			PLUGIN_DISPLAY_NAME_W,MB_ICONINFORMATION);
		return FS_EXEC_OK;
	} else if (_wcsnicmp(Verb,L"chmod ",6)==0) {
		MessageBoxW(MainWin,
			GetPluginUiLanguage()==1 ? L"chmod не поддерживается." : L"Chmod is not supported.",
			PLUGIN_DISPLAY_NAME_W,MB_ICONEXCLAMATION);
		return FS_EXEC_ERROR;
	} else
		return FS_EXEC_ERROR;
}

void __stdcall FsGetDefRootName(char* DefRootName,int maxlen)
{
	strlcpy(DefRootName,DefPluginTitle,maxlen);
}

void __stdcall FsContentPluginUnloading(void)
{
	ObjCacheFree();
	ShutdownGdiPlus();
	AppleMdShutdown();
	DisConnectIfNeeded();
	if (weInitializedCOM) {
		CoUninitialize();
		weInitializedCOM=FALSE;
		t_comOwnedByPlugin=FALSE;
		t_comInitedByUs=FALSE;
		t_comDepth=0;
	}
	firstinitialized=FALSE;
	if (g_csInit) {
		DeleteCriticalSection(&g_cs);
		g_csInit=FALSE;
	}
}

void __stdcall FsSetDefaultParams(FsDefaultParamStruct* dps)
{
	awlcopy(DefaultIniNameW,dps->DefaultIniName,sizeof(DefaultIniNameW)/2-1);
}
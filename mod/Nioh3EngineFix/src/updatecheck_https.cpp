// updatecheck_https.cpp - the update check's real transport, and the only file of it that can reach a network. Only the DLL that
// hosts the check builds it in and hands it to Tick; the tests of the check hand in their own and do not link WinHTTP.
#include "updatecheck.h"
#include <windows.h>
#include <winhttp.h>
#include <cstring>
#include "../../shared/send_gate.h"
namespace updatecheck {
namespace {
struct Endpoint { wchar_t host[1024], path[1024]; INTERNET_PORT port; };  // a url is under 1024 characters, so each part fits
bool ParseUrl(const wchar_t* url, Endpoint& e) {
    URL_COMPONENTS u{};u.dwStructSize=sizeof(u);
    u.dwHostNameLength=u.dwUrlPathLength=u.dwExtraInfoLength=u.dwUserNameLength=u.dwPasswordLength=(DWORD)-1;
    if(!url || wcslen(url)>1023 || !WinHttpCrackUrl(url,0,0,&u) ||
       u.nScheme!=INTERNET_SCHEME_HTTPS || !u.dwHostNameLength ||
       u.dwUserNameLength || u.dwPasswordLength || wcschr(url,L'#')) return false;
    wcsncpy_s(e.host,u.lpszHostName,u.dwHostNameLength);
    if(u.dwUrlPathLength) wcsncpy_s(e.path,u.lpszUrlPath,u.dwUrlPathLength); else wcscpy_s(e.path,L"/");
    if(u.dwExtraInfoLength) wcsncat_s(e.path,u.lpszExtraInfo,u.dwExtraInfoLength);
    e.port=u.nPort;return true;
}
struct HttpHandle {
    HINTERNET value;
    explicit HttpHandle(HINTERNET h) : value(h) {}
    ~HttpHandle() { if(value) WinHttpCloseHandle(value); }
    HttpHandle(const HttpHandle&)=delete;
    HttpHandle& operator=(const HttpHandle&)=delete;
};
}
// Configured HTTPS endpoint; no identifiers, cookies, automatic credentials or redirects.
bool HttpsGet(const wchar_t* url, char* body, size_t capacity, size_t* lengthOut) {
    size_t& length=*lengthOut;
    length=0;
    Endpoint e{};
    if(!ParseUrl(url,e)) return false;
    if(!send_gate::SendAllowed(e.host)) return false;
    const ULONGLONG start=GetTickCount64();
    HttpHandle session(WinHttpOpen(L"Nioh3EngineFix/update-check",WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.value || !WinHttpSetTimeouts(session.value,1000,2000,2000,2000)) return false;
    DWORD retries=0;
    if(!WinHttpSetOption(session.value,WINHTTP_OPTION_CONNECT_RETRIES,&retries,sizeof(retries))) return false;
    HttpHandle connection(WinHttpConnect(session.value,e.host,e.port,0));
    if(!connection.value) return false;
    const wchar_t* accept[]={L"application/json",nullptr};
    HttpHandle request(WinHttpOpenRequest(connection.value,L"GET",e.path,nullptr,
        WINHTTP_NO_REFERER,accept,WINHTTP_FLAG_SECURE));
    if(!request.value) return false;
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(!WinHttpSetOption(request.value,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect)) ||
       !WinHttpSetOption(request.value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled))) return false;
    if(!WinHttpSendRequest(request.value,L"Cache-Control: no-cache\r\n",(DWORD)-1L,
           WINHTTP_NO_REQUEST_DATA,0,0,0) ||
       !WinHttpReceiveResponse(request.value,nullptr)) return false;
    DWORD status=0,bytes=sizeof(status);
    if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&bytes,WINHTTP_NO_HEADER_INDEX) || status!=200) return false;
    // One extra byte detects oversized bodies, including responses without Content-Length.
    while(length<capacity) {
        if(GetTickCount64()-start>=8000) return false;
        DWORD got=0;
        if(!WinHttpReadData(request.value,body+length,(DWORD)(capacity-length),&got)) return false;
        if(!got) { body[length]='\0'; return true; }
        length+=got;
        if(length>=capacity) return false;
    }
    return false;
}
}

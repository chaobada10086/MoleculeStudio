#pragma once
#include "next/core/contracts.hpp"
#include <windows.h>
#ifdef near
#undef near
#endif
#include <cctype>
#include <limits>
#include <string>

namespace cdxmlencoding {
using r62::core::Error;
using r62::core::ErrorCode;
inline Error utf8(const std::wstring& wide,std::string& bytes){
    if(wide.empty()||wide.size()>INT_MAX)return Error(ErrorCode::InvalidText,"CDXML 文字长度无效");
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),int(wide.size()),nullptr,0,nullptr,nullptr);
    if(!n)return Error(ErrorCode::InvalidText,"CDXML 包含无效的 Unicode 字符");
    bytes.resize(n);WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data(),int(wide.size()),&bytes[0],n,nullptr,nullptr);
    return Error();
}
inline Error normalize(std::string& bytes,bool padded=false){
    const bool utf8bom=bytes.compare(0,3,"\xef\xbb\xbf")==0;
    const bool le=bytes.compare(0,2,"\xff\xfe")==0,be=bytes.compare(0,2,"\xfe\xff")==0;
    const bool little=le||(bytes.size()>=2&&bytes[0]=='<'&&bytes[1]==0);
    const bool big=be||(bytes.size()>=2&&bytes[0]==0&&bytes[1]=='<');
    if(little||big){
        size_t pos=le||be?2:0;std::wstring wide;wide.reserve((bytes.size()-pos)/2);
        for(;pos+1<bytes.size();pos+=2){
            unsigned a=(unsigned char)bytes[pos],b=(unsigned char)bytes[pos+1];
            wchar_t unit=wchar_t(little?(a|(b<<8)):(b|(a<<8)));
            if(!unit){if(padded)break;return Error(ErrorCode::InvalidText,"CDXML 中有无效的空字符");}
            wide.push_back(unit);
        }
        if(pos+1==bytes.size()&&(!padded||bytes[pos]))return Error(ErrorCode::InvalidText,"CDXML 的 UTF-16 字节不完整");
        auto err=utf8(wide,bytes);if(!err.ok())return err;
    }else{
        if(padded)while(!bytes.empty()&&!bytes.back())bytes.pop_back();
        if(utf8bom)bytes.erase(0,3);
    }
    if(bytes.compare(0,5,"<?xml")!=0||bytes.size()<6||!std::isspace((unsigned char)bytes[5]))return Error();
    auto end=bytes.find("?>");if(end==std::string::npos)return Error(ErrorCode::ParseError,"CDXML 的 XML 声明不完整");
    auto pos=bytes.find("encoding",5);if(pos>=end)return Error();
    auto quote=bytes.find_first_of("\"'",pos+8);if(quote>=end)return Error(ErrorCode::ParseError,"CDXML 的编码声明无效");
    auto close=bytes.find(bytes[quote],quote+1);if(close>=end)return Error(ErrorCode::ParseError,"CDXML 的编码声明无效");
    std::string name=bytes.substr(quote+1,close-quote-1),key;
    for(unsigned char c:name)key+=char(std::tolower(c));
    if(little||big){
        if(key!="utf-16"&&key!="utf16"&&!(little&&(key=="utf-16le"||key=="utf16le"))&&!(big&&(key=="utf-16be"||key=="utf16be")))
            return Error(ErrorCode::InvalidText,"CDXML 的 UTF-16 字节序与编码声明不一致");
    }else if(key!="utf-8"&&key!="utf8"){
        UINT cp=0;
        if(key=="gbk"||key=="gb2312"||key=="windows-936"||key=="cp936")cp=936;
        else if(key=="gb18030")cp=54936;
        else if(key=="windows-1252"||key=="cp1252")cp=1252;
        else if(key=="iso-8859-1")cp=28591;
        else if(key=="us-ascii"||key=="ascii"){
            for(unsigned char c:bytes)if(c>127)return Error(ErrorCode::InvalidText,"CDXML 含有 ASCII 范围以外的字符");
        }else return Error(ErrorCode::Unsupported,"CDXML 不支持所声明的编码："+name);
        if(utf8bom)return Error(ErrorCode::InvalidText,"CDXML 的 UTF-8 文件头与编码声明不一致");
        if(cp){
            if(bytes.size()>INT_MAX)return Error(ErrorCode::InvalidText,"CDXML 文件过大");
            int count=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),nullptr,0);
            if(!count)return Error(ErrorCode::InvalidText,"CDXML 字节与所声明的编码不符："+name);
            std::wstring wide(count,0);MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,bytes.data(),int(bytes.size()),&wide[0],count);
            auto err=utf8(wide,bytes);if(!err.ok())return err;
        }
    }
    if(name!="UTF-8")bytes.replace(quote+1,name.size(),"UTF-8");
    return Error();
}
}

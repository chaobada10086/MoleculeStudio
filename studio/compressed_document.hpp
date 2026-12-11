#pragma once
#include <windows.h>
#pragma push_macro("NTDDI_VERSION")
#if NTDDI_VERSION < 0x06020000
#undef NTDDI_VERSION
#define NTDDI_VERSION 0x06020000
#endif
#include <compressapi.h>
#pragma pop_macro("NTDDI_VERSION")
#include "next/persistence/persistence.hpp"

namespace compressed_document {
constexpr char magic[]="MSDOCZ1\n";
constexpr size_t magicSize=sizeof(magic)-1, headerSize=magicSize+8;
constexpr uint32_t maxExpanded=512u*1024u*1024u;

inline void append32(std::string& bytes,uint32_t number){
    for(unsigned i=0;i<4;++i)bytes.push_back(char((number>>(8*i))&255));
}
inline uint32_t read32(const char* bytes){
    uint32_t value=0;
    for(unsigned i=0;i<4;++i)value|=uint32_t(static_cast<unsigned char>(bytes[i]))<<(8*i);
    return value;
}
inline bool isCompressed(const std::string& bytes){return bytes.compare(0,magicSize,magic)==0;}

// Keep small or already compact files in the existing readable native format.
inline void encode(std::string& bytes){
    if(bytes.size()<1024*1024||bytes.size()>maxExpanded)return;
    SIZE_T size=0;
    std::string packed(magic,magicSize);
    append32(packed,static_cast<uint32_t>(bytes.size()));
    append32(packed,r62::persistence::crc32(bytes.data(),bytes.size()));
    // Keep a bounded output buffer even when a native document contains a
    // large preserved XML source. If it does not fit, keep the original bytes.
    constexpr size_t maxCompressed=128u*1024u*1024u;
    packed.resize(bytes.size()<maxCompressed?bytes.size():maxCompressed);
    COMPRESSOR_HANDLE compressor=nullptr;
    if(!CreateCompressor(COMPRESS_ALGORITHM_LZMS,nullptr,&compressor))return;
    const bool saved=Compress(compressor,&bytes[0],bytes.size(),&packed[headerSize],packed.size()-headerSize,&size);
    CloseCompressor(compressor);
    if(saved&&size+headerSize<bytes.size()){packed.resize(headerSize+size);bytes.swap(packed);}
}

inline r62::core::Error decode(std::string& bytes){
    using namespace r62::core;
    if(!isCompressed(bytes))return Error();
    if(bytes.size()<=headerSize)return Error(ErrorCode::Truncated,"压缩文档缺少数据。");
    const uint32_t length=read32(bytes.data()+magicSize);
    if(!length||length>maxExpanded)return Error(ErrorCode::LimitExceeded,"压缩文档的展开大小无效。");
    std::string unpacked(length,'\0');
    DECOMPRESSOR_HANDLE decompressor=nullptr;
    if(!CreateDecompressor(COMPRESS_ALGORITHM_LZMS,nullptr,&decompressor))
        return Error(ErrorCode::Unsupported,"无法初始化文档解压缩。");
    SIZE_T expanded=0;
    const bool loaded=Decompress(decompressor,&bytes[headerSize],bytes.size()-headerSize,&unpacked[0],length,&expanded);
    CloseDecompressor(decompressor);
    if(!loaded||expanded!=length||r62::persistence::crc32(unpacked.data(),unpacked.size())!=read32(bytes.data()+magicSize+4))
        return Error(ErrorCode::ParseError,"压缩文档的数据校验失败。");
    bytes.swap(unpacked);
    return Error();
}
}

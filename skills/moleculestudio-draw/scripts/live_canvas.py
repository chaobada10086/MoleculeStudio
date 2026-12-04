"""Windows transport for the native MoleculeStudio canvas."""
import ctypes
from ctypes import wintypes as win
import mmap
import struct
import uuid
import xml.etree.ElementTree as ET

user = ctypes.WinDLL('user32', use_last_error=True)
CALLBACK = ctypes.WINFUNCTYPE(win.BOOL, win.HWND, win.LPARAM)
user.EnumWindows.argtypes = [CALLBACK, win.LPARAM]
user.EnumChildWindows.argtypes = [win.HWND,CALLBACK,win.LPARAM]
user.IsWindowVisible.argtypes = [win.HWND]
user.GetClassNameW.argtypes = [win.HWND,win.LPWSTR,ctypes.c_int]
user.GetWindowTextW.argtypes = [win.HWND,win.LPWSTR,ctypes.c_int]


def windows():
    result = []
    def title(hwnd):
        buf = ctypes.create_unicode_buffer(1024)
        user.GetWindowTextW(hwnd,buf,len(buf))
        return buf.value
    @CALLBACK
    def visit(hwnd, parent):
        buf = ctypes.create_unicode_buffer(128)
        user.GetClassNameW(hwnd,buf,len(buf))
        if not user.IsWindowVisible(hwnd): return True
        if buf.value == 'MoleculeStudioShell':
            result.append({'window':int(hwnd),'title':title(parent or hwnd)})
        elif buf.value == 'MoleculeStudioTabs' and not parent:
            user.EnumChildWindows(hwnd,visit,hwnd)
        return True
    user.EnumWindows(visit,0)
    return result


class CopyData(ctypes.Structure):
    _fields_ = [('tag',ctypes.c_size_t),('length',win.DWORD),('data',ctypes.c_void_p)]


def exchange(hwnd, request):
    if hwnd not in {window['window'] for window in windows()}:
        raise ValueError('找不到指定 MoleculeStudio 窗口')
    nonce = uuid.uuid4().hex
    capacity = 8 * 1024 * 1024
    payload = ET.tostring(request,encoding='utf-8')
    if len(payload) > capacity-5: raise ValueError('绘图计划超过 8 MiB')
    with mmap.mmap(-1,capacity,tagname='Local\\MoleculeStudioAI-'+nonce) as shared:
        shared.write(struct.pack('<IB',len(payload),0)+payload)
        raw = ctypes.create_string_buffer(nonce.encode('ascii'))
        data = CopyData(0x4d534149,32,ctypes.cast(raw,ctypes.c_void_p))
        response = ctypes.c_size_t()
        send = user.SendMessageTimeoutW
        send.argtypes = [win.HWND,win.UINT,win.WPARAM,ctypes.POINTER(CopyData),win.UINT,win.UINT,ctypes.POINTER(ctypes.c_size_t)]
        if not send(hwnd,0x004a,0,ctypes.byref(data),0x0002,120000,ctypes.byref(response)):
            raise ValueError('窗口未及时响应，请重新读取画布确认操作结果')
        if response.value != 1: raise ValueError('此窗口未提供实时画布接口，请从更新后的快捷方式打开')
        size,ok = struct.unpack('<IB',shared[:5])
        if size > capacity-5: raise ValueError('无效的画布响应')
        text = shared[5:5+size].decode('utf-8')
        if not ok: raise ValueError(text)
        return text

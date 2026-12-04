"""Files retired from the Windows portable product, including inherited release payloads."""
from pathlib import PurePosixPath


def retired_payload(name):
    parts = PurePosixPath(name.casefold()).parts
    if not parts:
        return False
    if parts[0] in {"ocsr_runtime", "ai", "molscribe-optional"}:
        return True
    if parts[:2] == ("legal", "ai") and "third-party-sources" in parts:
        return True
    if parts[0] in {"ai_dsh.py", "dsh_proxy.py", "dsh_overlay.yml", "use-optional-molscribe",
                    "readme-ai.txt", "readme-ocsr.txt", "调用说明.md"}:
        return True
    if parts[:3] == ("chemistry_python", "lib", "site-packages") and len(parts) > 3:
        package = parts[3].partition("-")[0].removesuffix(".libs")
        return package in {"molscribe", "torchvision", "torchtext", "onmt", "opennmt_py", "timm",
                           "smilespe", "albumentations", "qudida", "gensim", "tensorboard",
                           "tensorboard_data_server", "huggingface_hub", "hf_xet"}
    return False

def portable_launcher(name):
    if name == "启动OCSR服务.cmd":
        args = '"%~dp0ocsr_service.py" --serve --cache "%TEMP%\\MoleculeStudio-OCSR-cache" --records "%~dp0recognition_records"'
    elif name in {"recognize.cmd", "识别图片.cmd"}:
        args = '"%~dp0ocsr_client.py" recognize'
    else:
        return None
    return ('@echo off\r\n"%~dp0chemistry_python\\python.exe" -E -s ' + args + ' %*\r\n').encode("ascii")

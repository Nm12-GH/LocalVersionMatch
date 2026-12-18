"""Nintendo Switch / Switch 2 Local Version Match sender & dumper (LDN + LCS + NIM)."""

from .delivery import (
    build_application_delivery_info,
    build_receiver_application_delivery_info,
    build_system_delivery_info,
)
from .firmware import extract_delivery_hmac_keys

from .nsp import UpdatePackage, load_keyfile, load_update_nsp, write_nsp

__all__ = [
    "DumpConfig",
    "SenderConfig",
    "UpdatePackage",
    "build_application_delivery_info",
    "build_receiver_application_delivery_info",
    "build_system_delivery_info",
    "extract_delivery_hmac_keys",
    "load_keyfile",
    "load_update_nsp",
    "run_dumper",
    "run_sender",
    "write_nsp",
]

def __getattr__(name):
    # The offline indexer does not need Linux wireless dependencies.
    if name in {"DumpConfig", "SenderConfig", "run_dumper", "run_sender"}:
        from . import link
        return getattr(link, name)
    raise AttributeError(name)

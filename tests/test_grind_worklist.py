"""Demangler cases for tools/grind_worklist.py (GCC 2.95 symbols from the game ELF)."""
import importlib.util
from pathlib import Path

_spec = importlib.util.spec_from_file_location(
    "grind_worklist", Path(__file__).resolve().parent.parent / "tools" / "grind_worklist.py")
gw = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gw)


def test_free_function_with_back_reference():
    assert gw.demangle("matMul__FP8Matrix44P8Matrix34T0") == "matMul(Matrix44*, Matrix34*, Matrix44*)"


def test_method_back_reference_counts_this():
    assert gw.demangle("__11ResourceMapPcT1") == "ResourceMap::ResourceMap(char*, char*)"


def test_destructor_and_void():
    assert gw.demangle("_$_16ListSafeIterator") == "ListSafeIterator::~ListSafeIterator()"
    assert gw.demangle("engineGetField__Fv") == "engineGetField()"


def test_plain_symbol_unchanged():
    assert gw.demangle("sub_011C4360") == "sub_011C4360"

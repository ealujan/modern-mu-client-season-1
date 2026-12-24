# Los tests de core/: un ejecutable por test_*.cpp (tests/CMakeLists.txt).
# WideText.h declares its functions only on Windows, so its test builds only there.
if(WIN32)
    mu_add_module_tests()
else()
    mu_add_module_tests(OTHER_SYSTEM test_wide_text.cpp)
endif()

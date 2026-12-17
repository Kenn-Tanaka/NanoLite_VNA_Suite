#ifndef NANOLITE_APP_VERSION_HPP
#define NANOLITE_APP_VERSION_HPP

// Calendar Versioning (CalVer): Ver. yyyymmdd.n
// Single source of truth shared by C++, CMakeLists.txt, and Win32 resources (.rc).
#define NANOLITE_VER_YEAR  2026
#define NANOLITE_VER_MONTH 12
#define NANOLITE_VER_DAY   17
#define NANOLITE_VER_REV   1

#define NANOLITE_VERSION_STR       "20261217.1"
#define NANOLITE_VERSION_DISPLAY   "Ver. 20261217.1"
#define NANOLITE_VERSION_WIN32_STR "2026.12.17.1"

#ifdef __cplusplus
namespace vna {
inline constexpr const char* kAppVersion = NANOLITE_VERSION_STR;
inline constexpr const char* kAppVersionDisplay = NANOLITE_VERSION_DISPLAY;
inline constexpr const char* kAppVersionWin32 = NANOLITE_VERSION_WIN32_STR;
}  // namespace vna
#endif

#endif  // NANOLITE_APP_VERSION_HPP

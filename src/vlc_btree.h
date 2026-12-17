#ifndef VLC_BTREE_H
#define VLC_BTREE_H

#ifdef _WIN32
  #ifdef VLC_BTREE_BUILD
    #define VLC_BTREE_API __declspec(dllexport)
  #else
    #define VLC_BTREE_API __declspec(dllimport)
  #endif
#else
  #define VLC_BTREE_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

VLC_BTREE_API const char *vlc_btree_version(void);

#ifdef __cplusplus
}
#endif

#endif /* VLC_BTREE_H */

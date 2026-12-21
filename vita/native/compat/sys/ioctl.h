/*
 * sys/ioctl.h de compatibilité pour compiler System.Native sur la Vita.
 * Pas d'ioctl sur la Vita : vita/shim/shim.c renvoie ENOSYS et logue une fois.
 */
#pragma once
int ioctl (int fd, unsigned long request, ...);

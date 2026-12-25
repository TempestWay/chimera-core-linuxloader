#include "sound.h"
#include "sort.h"
static U visibility, reshape;
#include "format.h"
#include "strings.h"
#include "workers.h"
static int prefix(const char *a, const char *b) {
  while (*b && *a == *b) {
    a++;
    b++;
  }
  return !*b;
}
static int runtime(const char *name) {
  U a = boot.args[0], b = boot.args[1], n = boot.args[2], result = 0;
#define IS(x) same(name, x)
  if (IS("usleep") && current) {
    r[0] = 0;
    ip = pop();
    tasks[current].wake=boot.frames+1+(U)((uint64_t)a*60/1000000);
    switchTo(tasks[current].parent);
    return 1;
  } else if (IS("gettimeofday")) {
    // Bound interpolation to one 60 Hz period even at the 50M step cap.
    uint64_t us = (uint64_t)boot.frames * 1000000 / 60 + (boot.steps-frameStartSteps)/3001;
    put(a, us / 1000000);
    put(a + 4, us % 1000000);
  } else if (IS("glutDisplayFunc"))
    boot.display = a;
  else if (IS("glutIdleFunc"))
    boot.idle = a;
  else if (IS("glutInitWindowSize")) {
    boot.width = a;
    boot.height = b;
  } else if (IS("glutCreateWindow")) {
    if (!makeScreen())
      return 0;
    result = 1;
  } else if (IS("glutReshapeFunc"))
    reshape = a;
  else if (IS("glutInit") || IS("glutInitDisplayMode") ||
           IS("glutInitWindowPosition") || IS("glutKeyboardFunc") ||
           IS("glutKeyboardUpFunc") || IS("glutSpecialFunc") ||
           IS("glutSpecialUpFunc") || IS("glutMouseFunc") ||
           IS("glutMotionFunc")) {
  } else if (IS("malloc") || IS("realloc") || IS("_Znaj") || IS("calloc")) {
    U len = IS("calloc") ? a * b : IS("realloc") ? b : a;
    if(IS("calloc") && b && len/b!=a){boot.error=1;return 1;}
    result=allocateBlock(len);
    if(!result)return 1;
    if(IS("realloc")&&a){
      U i=findBlock(a);
      if(i==blockCount||blocks[i].addr!=a||!blocks[i].used)return 0;
      U prev=blocks[i].used;
      memcpy(address(result),address(a),len<prev?len:prev);
      releaseBlock(a);
    }
  } else if (IS("free") || IS("_ZdlPv") || IS("_ZdaPv") ||
             IS("_ZNSt24__default_alloc_templateILb1ELi0EE10deallocateEPvj")) {
    releaseBlock(a);
  } else if (IS("sem_init"))
    put(a, n);
  else if (IS("sem_post"))
    put(a, get(a) + 1);
  else if (IS("sem_wait")) {
    if (!get(a))
      return 0;
    put(a, get(a) - 1);
  } else if (IS("setenv") ||
             IS("getenv") || IS("dlopen") || IS("iopl") || IS("usleep") ||
             IS("sleep") || IS("signal") || IS("pthread_mutex_init") ||
             IS("pthread_mutex_lock") || IS("pthread_mutex_unlock") ||
             IS("pthread_mutex_destroy") || IS("pthread_mutexattr_init") ||
             IS("pthread_mutexattr_settype") ||
             IS("pthread_mutexattr_destroy")) {
  } else if (IS("strstr")) {
    for(U i=0;i<1048576&&!boot.error;i++){
      U j=0;
      while(j<65536 && *address(b+j) && *address(a+i+j)==*address(b+j))j++;
      if(!*address(b+j)){result=a+i;break;}
      if(!*address(a+i))break;
    }
  } else if (IS("strcpy") || IS("strlen") || IS("strcmp") || IS("strncmp")) {
    for (U i = 0; i < 1048576 && !boot.error; i++) {
      if (IS("strncmp") && i >= n)
        break;
      if (IS("strcpy")) {
        result = a;
        B v = *address(b + i);
        *address(a + i) = v;
        if (!v)
          break;
      } else if (IS("strlen")) {
        if (!*address(a + i)) {
          result = i;
          break;
        }
      } else {
        result = *address(a + i) - *address(b + i);
        if (result || !*address(a + i))
          break;
      }
    }
  } else if (IS("glutVisibilityFunc"))
    visibility = a;
  else if (IS("glutPassiveMotionFunc") || IS("glutPostRedisplay") ||
           IS("glutSetCursor") || IS("glutIgnoreKeyRepeat")) {
  } else if (IS("pthread_self"))
    result = current + 1;
  else if (IS("pthread_create"))
    return launch(a, n, boot.args[3]);
  else if (IS("pthread_cond_wait") && current) {
    tasks[current].wait = a;
    r[0] = 0;
    ip = pop();
    switchTo(tasks[current].parent);
    return 1;
  } else if (IS("pthread_cond_signal") || IS("pthread_cond_broadcast")) {
    for (U i = 1; i <= created; i++)
      if (tasks[i].wait == a) {
        tasks[i].wait = 0;
        r[0] = 0;
        ip = pop();
        resumeWorker(i);
        return 1;
      }
  } else if (IS("pthread_attr_init") || IS("pthread_attr_destroy") ||
             IS("pthread_attr_setstacksize") ||
             IS("pthread_attr_setdetachstate") || IS("pthread_cond_init")) {
  } else if (IS("glXGetVideoSyncSGI"))
    put(a, boot.swaps);
  else if (IS("glXGetRefreshRateSGI"))
    put(a, 60);
  else if (IS("glXWaitVideoSyncSGI"))
    put(n, boot.swaps);
  else if (IS("XOpenDisplay") || IS("glXGetCurrentDisplay"))
    result = 0xa0d0000;
  else if (IS("glXGetCurrentContext") || IS("glXGetCurrentDrawable"))
    result = drawable;
  else if (
           IS("XDefaultScreen") || IS("XRootWindow"))
    result = 1;
  else if (IS("fopen") && pathIs(a, "/proc/bus/pci/00/1f.0"))
    result = PCI;
  else if (IS("fread") && boot.args[3] == PCI && b && n <= 256 / b) {
    for (U i = 0; i < b * n; i++)
      *address(a + i) = pci[i];
    result = n;
  } else if (IS("fclose") && a == PCI) {
  } else if (IS("open") &&
             (pathIs(a, "/dev/input/jj0") || pathIs(a, "/dev/input/jj1") ||
              pathIs(a, "/dev/tts/0") || pathIs(a, "/dev/tts/1")))
    result = ~0u;
  else if (IS("__errno_location")) {
    result = 0xa0d0800;
    put(result, 2);
  } else if (IS("open") && pathIs(a, "/dev/lbb"))
    result = LBB;
  else if (IS("open") && pathIs(a, "/dev/i2c/0"))
    result = I2C;
  else if (IS("close") && (a == LBB || a == I2C)) {
  } else if (IS("ioctl") && a >= 200 && a < 256) {
    if (b == 0x8927) {
      *address(n + 16) = 1;
      for (U i = 0; i < 6; i++)
        *address(n + 18 + i) = i + 2;
    } else if (b == 0x8915 || b == 0x891b || b == 0x8919) {
      put(n + 16, 2);
      put(n + 20, b == 0x8915   ? 0xc820a8c0
                  : b == 0x8919 ? 0xff20a8c0
                                : 0x00ffffff);
    } else if (b == 0x8913)
      put(n + 16, 0x43);
    else
      return 0;
  } else if (IS("ioctl")) {
    if (!device(a, b, n))
      return 0;
  } else if (IS("select") && a == LBB + 1) {
    result = !!pending;
    if (!result)
      put(b + 4, 0);
  } else if ((IS("read") || IS("write")) && a == LBB &&
             n <= sizeof shared - cursor) {
    for (U i = 0; i < n; i++, cursor++) {
      if (IS("read"))
        *address(b + i) = shared[cursor];
      else
        shared[cursor] = *address(b + i);
    }
    result = n;
  } else if (IS("glXChooseFBConfig")) {
    put(boot.args[3], 1);
    put(0xa0d0100, 1);
    result = 0xa0d0100;
  } else if (IS("glXCreatePbuffer")) {
    U width=1024,height=1024;
    for(U i=0;n && i<32;i++){
      U key=get(n+i*8);
      if(!key)break;
      if(key==0x8041)width=get(n+i*8+4);
      if(key==0x8040)height=get(n+i*8+4);
    }
    if(!width||!height||width>4096||height>4096)return 0;
    offWidth=width;offHeight=height;
    boot.pbuffers++;
    result=2;
  } else if (IS("glXMakeCurrent")){
    if(!switchTarget(b))return 0;
    if(b==2)boot.offPasses++;
    result=1;
  } else if (IS("glXCreateNewContext"))result=2;
  else if (IS("XFree"))
    result = 1;
  else if (graphics(name, &result)) {
  } else if (IS("glGenFencesNV") && a < 1024) {
    static U fence;
    for (U i = 0; i < a; i++)
      put(b + i * 4, ++fence);
  } else if (IS("glSetFenceNV") || IS("glFinishFenceNV") ||
             IS("glDeleteFencesNV")) {
  } else if (IS("glIsFenceNV") || IS("glTestFenceNV"))
    result = 1;
  else if (IS("glXDestroyPbuffer") || IS("glXDestroyContext")) {
  } else if (IS("glutExtensionSupported"))
    result = pathIs(a, "GL_ARB_vertex_program") ||
             pathIs(a, "GL_ARB_fragment_program") ||
             pathIs(a, "GL_EXT_framebuffer_object");
  else if (IS("_ZNSs4_Rep10_M_disposeERKSaIcE") ||
           IS("_ZNSs4_Rep10_M_destroyERKSaIcE")) {
  } else if (IS("_ZNSsC1ERKSs")) {
    put(a, get(b));
    result = a;
  } else if (IS("_ZNSs6assignEPKcj") || IS("_ZNSs6appendEPKcj")) {
    assign(a, b, n, IS("_ZNSs6appendEPKcj"));
    result = a;
  } else if (IS("_ZNSs6appendEjc") && b <= 4096) {
    for (U i = 0; i < b; i++)
      *address(0xa0d2000 + i) = n;
    assign(a, 0xa0d2000, b, 1);
    result = a;
  } else if (IS("_ZNSs6appendERKSs")) {
    assign(a, get(b), strsize(b), 1);
    result = a;
  } else if (IS("_ZNSsC1ERKSsjj") || IS("_ZNSs6assignERKSsjj") ||
             IS("_ZNSs6appendERKSsjj")) {
    U len = strsize(b), take = boot.args[3];
    if (n > len)
      return 0;
    assign(a, get(b) + n, take > len - n ? len - n : take,
           IS("_ZNSs6appendERKSsjj"));
    result = a;
  } else if (fileIO(name, &result)) {
  } else if (IS("fopen") || IS("open") ||
             IS("_ZNSt13basic_filebufIcSt11char_traitsIcEE4openEPKcSt13_Ios_"
                "Openmode")) {
    U p = IS("open") || IS("fopen") ? a : b;
    for (U i = 0; i < 127; i++)
      if (!(boot.path[i] = *address(p + i)))
        break;
    return 0;
  } else if (prefix(name, "_ZNKSs4find") || prefix(name, "_ZNKSs5rfind") ||
             prefix(name, "_ZNKSs13find_first_of") ||
             prefix(name, "_ZNKSs17find_first_not_of")) {
    U len = strsize(a), p = get(a), num = boot.args[3];
    result = ~0u;
    int rev = prefix(name, "_ZNKSs5rfind"), single = IS("_ZNKSs4findEcj"),
        set = prefix(name, "_ZNKSs1");
    if (len > 1048576 || (!single && num > 1048576))
      return 0;
    for (U i = rev ? 0 : n; i < len && (!rev || i <= n); i++) {
      int match = 0;
      if (single)
        match = *address(p + i) == (B)b;
      else if (set) {
        for (U j = 0; j < num; j++)
          if (*address(p + i) == *address(b + j)) {
            match = 1;
            break;
          }
        if (prefix(name, "_ZNKSs17"))
          match = !match;
      } else if (num <= len - i) {
        match = 1;
        for (U j = 0; j < num; j++)
          if (*address(p + i + j) != *address(b + j)) {
            match = 0;
            break;
          }
      }
      if (match) {
        result = i;
        if (!rev)
          break;
      }
    }
  } else if (IS("_ZNSs6assignERKSs")) {
    put(a, get(b));
    result = a;
  } else if (IS("_ZNSs12_M_leak_hardEv")) {
    assign(a, get(a), strsize(a), 0);
    result = a;
  } else if (IS("_ZNKSs7compareEPKc")) {
    U p = get(a);
    for (U i = 0; i < 1048576; i++) {
      result = *address(p + i) - *address(b + i);
      if (result || !*address(p + i))
        break;
    }
  } else if(IS("modff")){
    U exponent=(a>>23)&255;
    U integer=exponent<127?(a&0x80000000):exponent>=150?a:a&(~0u<<(150-exponent));
    put(b,integer);top=(top-1)&7;fp[top]=fl(a)-fl(integer);
  } else if(IS("asinf")||IS("acosf")){
    double x=fl(a),y=__builtin_sqrt(1-x*x);
    top=(top-1)&7;fp[top]=IS("asinf")?angle(x,y):angle(y,x);
  } else if (IS("log") || IS("logf") || IS("log10") || IS("exp") || IS("pow") ||
             IS("powf") || IS("cos") || IS("sin") || IS("sinf") || IS("cosf") ||
             IS("tan") || IS("tanf")) {
    int single =
        IS("logf") || IS("powf") || IS("cosf") || IS("sinf") || IS("tanf");
    double x = single ? fl(a) : read64(sp + 4),
           y = single ? fl(b) : read64(sp + 12);
    top = (top - 1) & 7;
    fp[top] = prefix(name, "log")
                  ? logarithm(x) / (IS("log10") ? 2.302585092994046 : 1)
              : prefix(name, "pow")
                  ? (x == 0 ? 0 : exponential(y * logarithm(x)))
              : IS("exp")           ? exponential(x)
              : prefix(name, "cos") ? sine(x + 1.5707963267948966)
              : prefix(name, "tan") ? sine(x) / sine(x + 1.5707963267948966)
                                    : sine(x);
  } else if (IS("snprintf") || IS("vsnprintf"))
    result = format(a, b, n, IS("snprintf") ? sp + 16 : boot.args[3]);
  else if (IS("sprintf") || IS("vsprintf"))
    result = format(a, 1048576, b, IS("sprintf") ? sp + 12 : n);
  else if (IS("printf") || IS("fprintf") || IS("puts") || IS("fflush")) {
  } else if (IS("strncat")) {
    U end = a + length(a), i = 0;
    while (i < n && i < 1048576 && !boot.error) {
      B ch = *address(b + i);
      if (!ch) break;
      *address(end + i) = ch;
      i++;
    }
    if (i == 1048576 && i < n) boot.error = 1;
    if (!boot.error) *address(end + i) = 0;
    result = a;
  } else if (IS("strcat")) {
    U end = a + length(a);
    for (U i = 0; i < 65536 && !boot.error; i++)
      if (!(*address(end + i) = *address(b + i)))
        break;
    result = a;
  } else if (IS("glutEntryFunc") || IS("pthread_detach") ||
             IS("pthread_setschedparam") || IS("pthread_attr_setschedparam") ||
             IS("pthread_attr_setschedpolicy") ||
             IS("pthread_cond_broadcast") || IS("pthread_cond_signal") ||
             IS("sem_destroy")) {
  } else if (IS("pthread_getschedparam")) {
    put(b, 0);
    put(n, 0);
  } else if (IS("time")) {
    result = 1167609600 + boot.frames / 60;
    if (a)
      put(a, result);
  } else if (IS("srand")) {
  } else if (IS("rand")) {
    static U seed = 1;
    seed = seed * 1103515245 + 12345;
    result = seed >> 1;
  } else if (IS("glutGet"))
    result = a == 102   ? 640
             : a == 103 ? 480
             : a == 700 ? boot.frames * 1000 / 60
                        : 0;
  else if (prefix(name,"SEGAAPI_")&&sound(name,&result)){}
  else if (IS("SEGAAPI_Init") || prefix(name, "SEGAAPI_Set") ||
           IS("SEGAAPI_Reset") || IS("SEGAAPI_Stop") || IS("SEGAAPI_Play") ||
           IS("SEGAAPI_Pause") || IS("SEGAAPI_UpdateBuffer")) {
  } else if (IS("pthread_once")) {
    if (!get(a)) {
      put(a, 1);
      ip = b;
      return 1;
    }
  } else if (IS("pthread_cond_destroy") || IS("pthread_join")) {
  } else if (IS("glutMainLoop") && boot.display) {
    if (visibility) {
      push(1);
      push(0xffffffb0);
      ip = visibility;
    } else {
      push(0xffffffc0);
      ip = boot.display;
    }
    return 1;
  } else if (IS("glutSwapBuffers") && gpu) {
    struct {
      U x, y, w, h, format, type;
      U *ptr;
    } read = {0, 0, 640, 480, 0x80e1, 0x1401, raw};
    gpu(217, (uint64_t)&read, 0, 0, 0, 0);
    for (U y = 0; y < 480; y++)
      for (U x = 0; x < 640; x++)
        pixels[y * 640 + x] = raw[(479 - y) * 640 + x] | 0xff000000;
    boot.swaps++;
    boot.changed = 0;
    for (U i = 0; i < 640 * 480; i++)
      if (pixels[i] != pixels[0])
        boot.changed++;
    if (boot.changed && !boot.visible)
      boot.visible = boot.frames;
  } else if (IS("gluOrtho2D") && gpu) {
    double args[] = {read64(sp + 4),
                     read64(sp + 12),
                     read64(sp + 20),
                     read64(sp + 28),
                     -1,
                     1};
    gpu(988, (uint64_t)args, 0, 0, 0, 0);
  } else if (IS("gluLookAt") && gpu) {
    double eye[3], front[3], up[3], side[3];
    float mat[16] = {0};
    mat[15] = 1;
    for (int i = 0; i < 3; i++) {
      eye[i] = read64(sp + 4 + 8 * i);
      front[i] = read64(sp + 28 + 8 * i) - eye[i];
      up[i] = read64(sp + 52 + 8 * i);
    }
    for (int i = 0; i < 3; i++) {
      int j = (i + 1) % 3, k = (i + 2) % 3;
      side[i] = front[j] * up[k] - front[k] * up[j];
    }
    for (int k = 0; k < 2; k++) {
      double *v = k ? side : front;
      double mag = __builtin_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
      if (mag)
        for (int i = 0; i < 3; i++)
          v[i] /= mag;
    }
    for (int i = 0; i < 3; i++) {
      int j = (i + 1) % 3, k = (i + 2) % 3;
      mat[i * 4] = side[i];
      mat[4 * i + 1] = side[j] * front[k] - side[k] * front[j];
      mat[i * 4 + 2] = -front[i];
      eye[i] = -eye[i];
    }
    float *ptr = mat;
    gpu(976, (uint64_t)&ptr, 0, 0, 0, 0);
    gpu(1084, (uint64_t)eye, 0, 0, 0, 0);
  } else if (IS("glutGetModifiers"))
    result = 0;
  else if (IS("inet_addr")) {
    U part = 0, shift = 0;
    for (U i = 0; i < 16; i++) {
      B v = *address(a + i);
      if (v == '.' || !v) {
        result |= part << shift;
        shift += 8;
        part = 0;
        if (!v || shift >= 32)
          break;
      } else
        part = part * 10 + v - '0';
    }
  } else if (IS("socket")) {
    static U fd = 200;
    result = fd++;
  } else if (a >= 200 && a < 256 &&
             (IS("bind") || IS("setsockopt") || IS("fcntl") || IS("close"))) {
  } else if (a >= 200 && a < 256 && (IS("sendto") || IS("send")))
    result = n;
  else if (a >= 200 && a < 256 &&
           (IS("recvfrom") || IS("recv") || IS("connect"))) {
    result = ~0u;
    put(0xa0d0800, 11);
  } else if (IS("select") && a >= 200 && a < 257)
    result = 0;
  else if (IS("inet_ntoa")) {
    result = 0xa0d1000;
    U p = result;
    for (U i = 0; i < 4; i++) {
      U part = (a >> (8 * i)) & 255;
      if (part >= 100)
        *address(p++) = '0' + part / 100;
      if (part >= 10)
        *address(p++) = '0' + part / 10 % 10;
      *address(p++) = '0' + part % 10;
      *address(p++) = i == 3 ? 0 : '.';
    }
  } else if (IS("system"))
    result = ~0u;
  else if (IS("getenv"))
    result = 0;
  else if ((IS("read") || IS("write") || IS("close") || IS("tcflush")) &&
           a == ~0u) {
    put(0xa0d0800, 9);
    result = ~0u;
  } else if (IS("qsort"))
    return sortStart(a, b, n, boot.args[3]);
  else if (IS("isprint"))
    result = a >= 32 && a <= 126;
  else if (IS("isspace"))
    result = a == 32 || (a >= 9 && a <= 13);
  else if (IS("isdigit"))
    result = a >= 48 && a <= 57;
  else if (IS("isxdigit"))
    result = (a >= 48 && a <= 57) || ((a | 32) >= 97 && (a | 32) <= 102);
  else if (IS("tolower"))
    result = a >= 65 && a <= 90 ? a + 32 : a;
  else if (IS("toupper"))
    result = a >= 97 && a <= 122 ? a - 32 : a;
  else if (IS("gluErrorString")) {
    const char *msg = a == 0x500   ? "invalid enumerant"
                      : a == 0x501 ? "invalid value"
                      : a == 0x502 ? "invalid operation"
                                   : "OpenGL error";
    result = 0xa0d1200;
    for (U i = 0;; i++)
      if (!(*address(result + i) = msg[i]))
        break;
  } else
    return 0;
  r[0] = result;
  ip = pop();
  return 1;
}

/**
 * @file clock.c
 * @author Joe Wingbermuehle
 * @date 2005-2006
 *
 * @brief Clock tray component.
 *
 */
 
#include "jwm.h"
#include "clock.h"
#include "tray.h"
#include "color.h"
#include "font.h"
#include "timing.h"
#include "main.h"
#include "command.h"
#include "cursor.h"
#include "popup.h"
#include "misc.h"
#include "settings.h"
#include "event.h"
#include "action.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#define JWM_ZZ_FILE     "/etc/jwm/jwm_zz"
#define JWM_ZZ_SCRIPT   "/etc/jwm/jwm_zz.sh"
#define JWM_ZZ_MAX_LEN  64
#define JWM_ZZ_MARK     "@ZZ@"

/** Structure to respresent a clock tray component. */
typedef struct ClockType {

   TrayComponentType *cp;        /**< Common component data. */
   
   char *format;                 /**< The time format to use. */
   char *zone;                   /**< The time zone to use (NULL = local). */
   struct ActionNode *actions;   /**< Actions */
   TimeType lastTime;            /**< Currently displayed time. */
   
   /* The following are used to control popups. */
   int mousex;                /**< Last mouse x-coordinate. */
   int mousey;                /**< Last mouse y-coordinate. */
   TimeType mouseTime;        /**< Time of the last mouse motion. */
   
   int userWidth;             /**< User-specified clock width (or 0). */
   struct ClockType *next;    /**< Next clock in the list. */
   
} ClockType;

/** The default time format to use. */
static const char *DEFAULT_FORMAT = "%I:%M %p";

static ClockType *clocks;

/* @ZZ@ 状态 */
static unsigned int zz_count = 0;
static unsigned char zz_n = 1;
static char zz_value[JWM_ZZ_MAX_LEN + 1] = {0};

/* 正在运行的脚本进程 PID */
static pid_t zz_script_pid = -1;

static void Create(TrayComponentType *cp);
static void Resize(TrayComponentType *cp);
static void Destroy(TrayComponentType *cp);
static void ProcessClockButtonPress(TrayComponentType *cp,
                                    int x, int y, int button);
static void ProcessClockButtonRelease(TrayComponentType *cp,
                                      int x, int y, int button);
static void ProcessClockMotionEvent(TrayComponentType *cp,
                                    int x, int y, int mask);
									
static void DrawClock(ClockType *clk, const TimeType *now);

static void SignalClock(const struct TimeType *now, int x, int y, Window w,
                        void *data);

static void ReadJwmZz(void);
static void RunJwmZzScript(void);
static void UpdateJwmZz(void);
static const char *ReplaceJwmZz(const char *input);

/** Initialize clocks. */
void InitializeClock(void)
{
   clocks = NULL;
}

/** Start clock(s). */
void StartupClock(void)
{
   ClockType *clk;
   for(clk = clocks; clk; clk = clk->next) {
      if(clk->cp->requestedWidth == 0) {
         clk->cp->requestedWidth = 1;
      }
      if(clk->cp->requestedHeight == 0) {
         clk->cp->requestedHeight = GetStringHeight(FONT_CLOCK) + 4;
      }
   }
}

/** Destroy clock(s). */
void DestroyClock(void)
{
   while(clocks) {
      ClockType *cp = clocks->next;
	  
      if(clocks->format) {
         Release(clocks->format);
      }
      if(clocks->zone) {
         Release(clocks->zone);
      }
      DestroyActions(clocks->actions);
      UnregisterCallback(SignalClock, clocks);
	  
      Release(clocks);
      clocks = cp;
   }
}

/** Create a clock tray component. */
TrayComponentType *CreateClock(const char *format, const char *zone,
                               int width, int height)
{

   TrayComponentType *cp;
   ClockType *clk;

   clk = Allocate(sizeof(ClockType));
   clk->next = clocks;
   clocks = clk;

   clk->mousex = -settings.doubleClickDelta;
   clk->mousey = -settings.doubleClickDelta;
   clk->mouseTime.seconds = 0;
   clk->mouseTime.ms = 0;
   clk->userWidth = 0;

   if(!format) {
      format = DEFAULT_FORMAT;
   }

   clk->format = CopyString(format);
   clk->zone = CopyString(zone);
   clk->actions = NULL;
   memset(&clk->lastTime, 0, sizeof(clk->lastTime));

   cp = CreateTrayComponent();
   cp->object = clk;
   clk->cp = cp;

   if(width > 0) {
      cp->requestedWidth = width;
      clk->userWidth = 1;
   } else {
      cp->requestedWidth = 0;
      clk->userWidth = 0;
   }
   cp->requestedHeight = height;
   
   cp->Create = Create;
   cp->Resize = Resize;
   cp->Destroy = Destroy;
   cp->ProcessButtonPress = ProcessClockButtonPress;
   cp->ProcessButtonRelease = ProcessClockButtonRelease;
   cp->ProcessMotionEvent = ProcessClockMotionEvent;

   RegisterCallback(Min(900, settings.popupDelay / 2), SignalClock, clk);

   return cp;
}

/** Add an action to a clock. */
void AddClockAction(TrayComponentType *cp,
                    const char *action,
                    int mask)
{
   ClockType *clock = (ClockType*)cp->object;
   AddAction(&clock->actions, action, mask);
}

/** Initialize a clock tray component. */
void Create(TrayComponentType *cp)
{
   cp->pixmap = JXCreatePixmap(display, rootWindow, cp->width, cp->height,
                               rootDepth);
}

/** Resize a clock tray component. */
void Resize(TrayComponentType *cp)
{

   ClockType *clk;
   TimeType now;

   Assert(cp);
   
   clk = (ClockType*)cp->object;
   
   Assert(clk);

   if(cp->pixmap != None) {
      JXFreePixmap(display, cp->pixmap);
   }

   cp->pixmap = JXCreatePixmap(display, rootWindow, cp->width, cp->height,
                               rootDepth);
							   
   memset(&clk->lastTime, 0, sizeof(clk->lastTime));
   
   GetCurrentTime(&now);
   DrawClock(clk, &now);
   
}

/** Destroy a clock tray component. */
void Destroy(TrayComponentType *cp)
{
   Assert(cp);
   if(cp->pixmap != None) {
      JXFreePixmap(display, cp->pixmap);
   }
}

/** Process a press event on a clock tray component. */
void ProcessClockButtonPress(TrayComponentType *cp, int x, int y, int button)
{
   const ClockType *clk = (ClockType*)cp->object;
   ProcessActionPress(clk->actions, cp, x, y, button);
}

void ProcessClockButtonRelease(TrayComponentType *cp, int x, int y, int button)
{
   const ClockType *clk = (ClockType*)cp->object;
   ProcessActionRelease(clk->actions, cp, x, y, button);
}

/** Process a motion event on a clock tray component. */
void ProcessClockMotionEvent(TrayComponentType *cp,
                             int x, int y, int mask)
{
   ClockType *clk = (ClockType*)cp->object;
   clk->mousex = cp->screenx + x;
   clk->mousey = cp->screeny + y;
   GetCurrentTime(&clk->mouseTime);
}

/**
 * 读取 /etc/jwm/jwm_zz。
 *
 * 文件格式：
 *   第 1 字节：N
 *   第 2 字节起：最多 64 字节显示内容
 */
static void ReadJwmZz(void)
{
   FILE *fp;
   unsigned char buf[JWM_ZZ_MAX_LEN + 1];
   size_t n;
   unsigned char interval;

   /* 文件不存在时：N=1，@ZZ@ 为空 */
   zz_n = 1;
   memset(zz_value, 0, sizeof(zz_value));

   fp = fopen(JWM_ZZ_FILE, "rb");
   if(!fp) {      return;   }

   n = fread(buf, 1, sizeof(buf), fp);
   fclose(fp);

   if(n == 0) {      return;   }

   /* 第一个字节是 N；0 按 1 处理 */
   interval = buf[0];
   if(interval == 0) {      interval = 1;   }

   zz_n = interval;

   /* 从第二个字节开始，最多取 64 字节 */
   if(n > 1) {
      size_t copy_len = n - 1;

      if(copy_len > JWM_ZZ_MAX_LEN) {         copy_len = JWM_ZZ_MAX_LEN;      }

      memcpy(zz_value, buf + 1, copy_len);
   }
}

/**
 * 后台执行生成脚本。
 *
 * 如果上一次启动的脚本仍未退出，则跳过本次启动。
 */
static void RunJwmZzScript(void)
{
   pid_t pid;
   int status;

   /* 非阻塞回收已经退出的脚本进程 */
   if(zz_script_pid > 0) {
      if(waitpid(zz_script_pid, &status, WNOHANG) == zz_script_pid) {         zz_script_pid = -1;
      } else {
         /* 脚本仍在运行，跳过 */
         return;
      }
   }

   pid = fork();

   if(pid < 0) {      return;   }

   if(pid == 0) {
      /* 第一个子进程再 fork，让脚本由 init 收养 */
      pid_t pid2 = fork();

      if(pid2 < 0) {         _exit(127);      }
      if(pid2 == 0) {         execl(JWM_ZZ_SCRIPT, JWM_ZZ_SCRIPT, (char *)NULL);         _exit(127);      }

      _exit(0);
   }

   /* 父进程不等待，只记录第一个子进程 PID */
   zz_script_pid = pid;
}

/**
 * 累计一次时钟回调。
 *
 * 达到 N 次后读取 jwm_zz，并后台执行生成脚本。
 */
static void UpdateJwmZz(void)
{
   zz_count++;

   if(zz_n == 0) {      zz_n = 1;   }

   if(zz_count >= zz_n) {
      zz_count = 0;

      ReadJwmZz();
      RunJwmZzScript();
   }
}

/**
 * 将格式字符串中的 @ZZ@ 替换为 zz_value。
 */
static const char *ReplaceJwmZz(const char *input)
{
   static char output[1024];
   const char *pos;
   size_t prefix_len;

   pos = strstr(input, JWM_ZZ_MARK);
   if(!pos) {      return input;   }

   prefix_len = (size_t)(pos - input);

   snprintf(      output,      sizeof(output),      "%.*s%s%s",      (int)prefix_len,      input,      zz_value,      pos + strlen(JWM_ZZ_MARK)   );

   return output;
}

/** Update a clock tray component. */
void SignalClock(const TimeType *now, int x, int y, Window w, void *data)
{

   ClockType *cp = (ClockType*)data;
   const char *longTime;

   /* 只有格式中包含 @ZZ@ 的时钟才累计、读取和执行脚本 */
   if(strstr(cp->format, JWM_ZZ_MARK)) {
      UpdateJwmZz();
   }

   DrawClock(cp, now);

   if(cp->cp->tray->window == w &&
      abs(cp->mousex - x) < settings.doubleClickDelta &&
      abs(cp->mousey - y) < settings.doubleClickDelta) {

      if(GetTimeDifference(now, &cp->mouseTime) >= settings.popupDelay) {
         longTime = GetTimeString("%c", cp->zone);
         ShowPopup(x, y, longTime, POPUP_CLOCK);
      }
   }
   
}

/** Draw a clock tray component. */
void DrawClock(ClockType *clk, const TimeType *now)
{

   TrayComponentType *cp = clk->cp;
   const char *timeString;
   char *tmpTimeString;
   char *token;
   int tokenWidth;
   int maxTokenWidth;
   int tmpWidth;
   int linesCount;
   int sheight;
   int yoffset;

   /* Only draw if the time changed. */
   if(now->seconds == clk->lastTime.seconds) {
      return;
   }

   /* Determine if the clock is the right size. */
   timeString = GetTimeString(clk->format, clk->zone);
   timeString = ReplaceJwmZz(timeString);

   tmpTimeString = CopyString(timeString);
   token = strtok(tmpTimeString, "\n");
   
   linesCount = 0;
   tmpWidth = 0;
   maxTokenWidth = 0;

   while(token) {
      linesCount++;
      tmpWidth = GetStringWidth(FONT_CLOCK, token);
      if(tmpWidth > maxTokenWidth) {
         maxTokenWidth = tmpWidth;
      }
	  
      token = strtok(NULL, "\n");
   }

   /**< Resize clock if width of time/date string bigger than component width */
   if(maxTokenWidth > cp->width) {
      clk->cp->requestedWidth = maxTokenWidth + CLOCK_BORDER_SIZE * 2;
      ResizeTray(clk->cp->tray);
   }

   sheight = GetStringHeight(FONT_CLOCK);
   yoffset = (cp->height - sheight) / 2;

   if(linesCount > 1) {
      yoffset = (cp->height - sheight * linesCount) / 2;
   }

   /* Clear the area. */
   if(colors[COLOR_CLOCK_BG1] == colors[COLOR_CLOCK_BG2]) {
      JXSetForeground(display, rootGC, colors[COLOR_CLOCK_BG1]);
      JXFillRectangle(display, cp->pixmap, rootGC, 0, 0,
                       cp->width, cp->height);
   } else {
      DrawGradient(cp->pixmap, rootGC,
                    colors[COLOR_CLOCK_BG1], colors[COLOR_CLOCK_BG2],
                    0, 0, cp->width, cp->height,gradients[COLOR_CLOCK_BG1]);
   }

   /* Draw the clock. */
   Release(tmpTimeString);
   tmpTimeString = CopyString(timeString);
   token = strtok(tmpTimeString, "\n");

   int i = 1;
   while(token) {
      tokenWidth = GetStringWidth(FONT_CLOCK, token);
      RenderString(cp->pixmap, FONT_CLOCK, COLOR_CLOCK_FG,
                   (cp->width - tokenWidth) / 2, yoffset - 1,
                   cp->width, token);
				   
      yoffset += sheight * i;
      token = strtok(NULL, "\n");
   }

   UpdateSpecificTray(clk->cp->tray, clk->cp);
   Release(tmpTimeString);
}

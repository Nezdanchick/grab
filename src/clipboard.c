#include "clipboard.h"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void copy_to_clipboard(const char *text, size_t len) {
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "Error: failed to open X11 display\n");
        exit(1);
    }

    Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);

    Atom clipboard = XInternAtom(display, "CLIPBOARD", False);
    Atom targets = XInternAtom(display, "TARGETS", False);
    Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
    Atom text_atom = XInternAtom(display, "TEXT", False);

    XSetSelectionOwner(display, clipboard, window, CurrentTime);
    if (XGetSelectionOwner(display, clipboard) != window) {
        fprintf(stderr, "Error: failed to acquire clipboard ownership\n");
        XCloseDisplay(display);
        exit(1);
    }
    XFlush(display);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        exit(1);
    }
    if (pid > 0) {
        _exit(0);
    }

    setsid();
    fclose(stdin);
    fclose(stdout);
    fclose(stderr);

    XEvent event;
    while (1) {
        XNextEvent(display, &event);
        if (event.type == SelectionClear) {
            break;
        }
        if (event.type == SelectionRequest) {
            XSelectionRequestEvent *req = &event.xselectionrequest;
            XSelectionEvent respond;
            memset(&respond, 0, sizeof(respond));

            respond.type = SelectionNotify;
            respond.display = req->display;
            respond.requestor = req->requestor;
            respond.selection = req->selection;
            respond.target = req->target;
            respond.time = req->time;
            respond.property = None;

            if (req->target == targets) {
                Atom supported[] = {targets, utf8, XA_STRING, text_atom};
                XChangeProperty(display, req->requestor, req->property, XA_ATOM, 32,
                                PropModeReplace, (unsigned char *)supported, 4);
                respond.property = req->property;
            } else if (req->target == utf8 || req->target == XA_STRING || req->target == text_atom) {
                XChangeProperty(display, req->requestor, req->property, req->target, 8,
                                PropModeReplace, (unsigned char *)text, (int)len);
                respond.property = req->property;
            }

            XSendEvent(display, req->requestor, False, 0, (XEvent *)&respond);
            XFlush(display);
        }
    }

    XDestroyWindow(display, window);
    XCloseDisplay(display);
}

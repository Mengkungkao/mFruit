/* Whether the sender of a call may do a polkit action, asked of polkit
 * (org.freedesktop.PolicyKit1 on the system bus) for the sender's bus
 * name. Root may do anything without asking. When the call allows
 * interactive authorization, polkit may ask for a password through the
 * caller's authentication agent first. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* With no action (NULL), only who the caller is: polkit is not asked. */
void system_authorize_async (GDBusConnection *bus, GDBusMethodInvocation *invocation, const char *action,
                             GAsyncReadyCallback callback, gpointer data);
/* The caller, if allowed. If not: SYSTEM_ERROR_ACCESS_DENIED, or
 * SYSTEM_ERROR_INTERACTIVE when a password would do but no one was asked;
 * SYSTEM_ERROR_ACCESS_DENIED too when polkit cannot be asked. */
SystemCaller *system_authorize_finish (GAsyncResult *result, GError **error);

G_END_DECLS

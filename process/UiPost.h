#pragma once

#include <QCoreApplication>
#include <QPointer>

#include <utility>

// How a pool task hands its result to the UI thread. `work` runs there, and
// only when `owner` is still alive.
//
// The call is queued on the application object, not on `owner`, and the
// pointer is checked inside it. Checking on the worker and then posting to
// the owner is a race: the UI thread can destroy the owner between the two.
// The application outlives every window, and the check then runs on the
// thread that does the destroying. See
// docs/decisions/0006-pool-results-post-to-the-application.md.
template <typename Owner, typename Work>
void postToUi(const QPointer<Owner> &owner, Work work)
{
    QMetaObject::invokeMethod(QCoreApplication::instance(), [owner, work = std::move(work)]() mutable {
        if (!owner.isNull())
            work();
    }, Qt::QueuedConnection);
}

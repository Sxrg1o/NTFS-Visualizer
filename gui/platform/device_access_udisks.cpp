// Linux: the device is opened by UDisks2, the service desktops use to mount
// removable drives. It checks with polkit, which shows the desktop's password
// dialog, and hands back a read-only file descriptor.
#include "platform/device_access.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QVariantMap>

#include <fcntl.h>

namespace platform {

namespace {

const QString kService = QStringLiteral("org.freedesktop.UDisks2");
// The user may take a while to type the password
constexpr int kPromptTimeoutMs = 5 * 60 * 1000;

GrantResult not_granted(GrantStatus status, const QString& message) {
    GrantResult result;
    result.status = status;
    result.message = message.toStdString();
    return result;
}

} // namespace

GrantResult request_device_access(const std::string& path, void* /*parent_window*/) {
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) return not_granted(GrantStatus::Unavailable, QStringLiteral("no D-Bus system bus"));

    // /dev/sdb1 (or a symlink such as /dev/disk/by-label/X) -> UDisks2 object
    QDBusMessage resolve = QDBusMessage::createMethodCall(
        kService, QStringLiteral("/org/freedesktop/UDisks2/Manager"),
        QStringLiteral("org.freedesktop.UDisks2.Manager"), QStringLiteral("ResolveDevice"));
    resolve << QVariantMap{{QStringLiteral("path"), QString::fromStdString(path)}} << QVariantMap{};
    QDBusMessage reply = bus.call(resolve);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        return not_granted(GrantStatus::Unavailable, QStringLiteral("UDisks2: ") + reply.errorMessage());
    }
    const auto objects = qdbus_cast<QList<QDBusObjectPath>>(reply.arguments().value(0));
    if (objects.isEmpty()) {
        return not_granted(GrantStatus::Failed, QStringLiteral("UDisks2 does not know this device"));
    }

    // Read-only, not exclusive: the partition may stay mounted
    QDBusMessage open = QDBusMessage::createMethodCall(kService, objects.first().path(),
                                                       QStringLiteral("org.freedesktop.UDisks2.Block"),
                                                       QStringLiteral("OpenDevice"));
    open << QStringLiteral("r") << QVariantMap{};
    open.setInteractiveAuthorizationAllowed(true);
    reply = bus.call(open, QDBus::Block, kPromptTimeoutMs);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        const QString name = reply.errorName();
        if (name == QStringLiteral("org.freedesktop.UDisks2.Error.NotAuthorizedDismissed")) {
            return not_granted(GrantStatus::Cancelled, QString());
        }
        if (name == QStringLiteral("org.freedesktop.UDisks2.Error.NotAuthorizedCanObtain")) {
            return not_granted(GrantStatus::Failed,
                               QStringLiteral("not authorized; is a polkit authentication agent running?"));
        }
        return not_granted(GrantStatus::Failed, QStringLiteral("UDisks2: ") + reply.errorMessage());
    }

    const auto descriptor = qdbus_cast<QDBusUnixFileDescriptor>(reply.arguments().value(0));
    // The QDBusUnixFileDescriptor closes its own copy: keep a duplicate
    const int fd = descriptor.isValid() ? ::fcntl(descriptor.fileDescriptor(), F_DUPFD_CLOEXEC, 0) : -1;
    if (fd < 0) return not_granted(GrantStatus::Failed, QStringLiteral("UDisks2 returned no file descriptor"));

    GrantResult result;
    result.status = GrantStatus::Granted;
    result.grant = std::make_shared<DeviceGrant>(path, fd, false);
    return result;
}

} // namespace platform

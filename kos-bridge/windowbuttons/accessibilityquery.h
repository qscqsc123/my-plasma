#pragma once

#include "accessibilitylayout.h"

#include <QObject>
#include <QThread>
#include <functional>

namespace KOS
{

class AccessibilityReader final : public QObject
{
public:
    explicit AccessibilityReader(QObject *parent);
    ~AccessibilityReader() override;

    // Deleting the request handle suppresses its result. | 删除请求句柄后不再交付结果。
    QObject *query(uint pid, const QString &caption, std::function<void(std::optional<AccessibleTitlebar>)> done);

private:
    QThread m_thread;
    QObject *m_worker;
};

} // namespace KOS
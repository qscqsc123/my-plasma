#pragma once

#include <QByteArray>
#include <QRect>
#include <epoxy/gl.h>

namespace KOS
{

// The caller owns the GL context and must make it current before destruction.
// Never map a busy buffer or wait for the compositor's GPU in its paint hook.
// GL 上下文由调用方持有，调用方须在析构前将其设为当前上下文。
// 不要映射忙碌的缓冲区，也不要在合成器绘制钩子中等待 GPU。
class TitlebarReadback
{
public:
    ~TitlebarReadback();
    TitlebarReadback() = default;
    TitlebarReadback(const TitlebarReadback &) = delete;
    TitlebarReadback &operator=(const TitlebarReadback &) = delete;

    bool enqueue(GLuint framebuffer, const QSize &targetSize, const QRect &rect);
    bool take(QByteArray &pixels);
    bool pending() const { return m_fence != nullptr; }
    void discard();

private:
    GLuint m_buffer = 0;
    GLsync m_fence = nullptr;
    qsizetype m_bytes = 0;
    QByteArray m_clearPixels;
    bool m_reusable = false;
};

} // namespace KOS

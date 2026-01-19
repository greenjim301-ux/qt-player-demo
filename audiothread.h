#ifndef __AUDIOTHREAD_H__
#define __AUDIOTHREAD_H__

#include <QtFFmpegMediaPluginImpl/private/qffmpegvideobuffer_p.h>
#include <QtMultimedia/QAudioSink>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <thread>

class CAudioThread {
public:
	void start();
	void stop();
	void pause();
	void resume();
	void pushFrame(QFFmpeg::AVFrameUPtr frame, int64_t pts);
	void clearQue();

private:
	void doOutput();

private:
	enum STATE {
		NONE = 0,
		PAUSE,
		RUNNING,
		DECODEONE,
	};

	std::atomic_int8_t m_state = 0;
	std::atomic_bool m_stop = false;
	std::atomic_bool m_pause = false;
	int64_t m_lastTime = INT64_MAX;
	int64_t m_lastPts = INT64_MAX;

	struct SBuf {
		uint8_t *buf;
		int size;
		int datasize;
		int offset;
	};

	struct SAudioFrame {
		QFFmpeg::AVFrameUPtr frame;
		int64_t pts;
		SBuf buf;
	};

	QIODevice *m_ioDevice = nullptr;
	SwrContext *m_swrCtx = nullptr;
	std::unique_ptr<QAudioSink> m_audioSink;
	std::condition_variable m_cond;
	std::mutex m_mutex;
	std::unique_ptr<std::thread> m_worker;
	std::queue<SAudioFrame> m_queue;
	std::queue<SBuf> m_bufQue;
};
#endif
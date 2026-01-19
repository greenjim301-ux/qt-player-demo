
#ifndef __DECODETHREAD_H__
#define __DECODETHREAD_H__
#include "audiothread.h"
#include "blockque.h"
#include "mediaframecb.h"
#include <QtMultimedia/QVideoSink>
#include <atomic>
#include <thread>

class CDecodeThread {
public:
	explicit CDecodeThread(QVideoSink *s, std::shared_ptr<CBlockQue> q, CMediaFrameCb *cb,
	                       AVCodecContext *ctx, AVCodecContext *actx, int vi, int ai, int fi)
	    : m_videoSink(s), m_queue(q), m_frameCb(cb), m_codecCtx(ctx), m_aCodecCtx(actx), m_vIdx(vi),
	      m_aIdx(ai), m_frameInter(fi) {}

	void start();
	void stop();
	void pause();
	void resume();
	void decodeOne(int64_t pts);
	void clearQue();

private:
	void doDecode();
	void onVideoFrame(QFFmpeg::AVFrameUPtr frame, int64_t pts);

private:
	enum STATE {
		NONE = 0,
		PAUSE,
		RUNNING,
	};
	std::atomic_int8_t m_state = 0;

	std::atomic_bool m_stop = false;
	std::atomic_bool m_pause = false;
	std::atomic_bool m_decodeOne = false;
	int m_d1cnt = 0;
	int m_frameInter = 0;
	int m_vIdx;
	int m_aIdx;
	int64_t m_lastTime = INT64_MAX;
	int64_t m_lastPts = INT64_MAX;
	int64_t m_targetPts;
	AVCodecContext *m_codecCtx;
	AVCodecContext *m_aCodecCtx;
	CMediaFrameCb *m_frameCb;
	QVideoSink *m_videoSink;

	std::condition_variable m_cond;
	std::mutex m_mutex;
	std::unique_ptr<std::thread> m_worker;
	std::unique_ptr<CAudioThread> m_audioThread;
	std::shared_ptr<CBlockQue> m_queue;
};

#endif
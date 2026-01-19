#ifndef __BLOCKQUE_H__
#define __BLOCKQUE_H__
#include <condition_variable>
#include <mutex>
#include <queue>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

class CBlockQue {
public:
	explicit CBlockQue(size_t s) : m_cap(s) {}
	~CBlockQue() { stop(); }

	void push(AVPacket *p);
	AVPacket *pop();
	void clear();
	void stop();
	void enableCap(bool b);

private:
	bool m_enableCap = true;
	bool m_stop = false;
	bool m_wCapDown = false;
	size_t m_cap;
	std::mutex m_mutex;
	std::condition_variable m_cond;
	std::queue<AVPacket *> m_queue;
};

#endif
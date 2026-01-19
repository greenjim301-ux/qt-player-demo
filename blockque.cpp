#include "blockque.h"
#include <unistd.h>

void CBlockQue::push(AVPacket *p) {
	std::unique_lock<std::mutex> lk(m_mutex);
	if (m_queue.size() >= m_cap && m_enableCap) {
		m_wCapDown = true;
		m_cond.wait(lk, [this] { return m_stop || !m_wCapDown || !m_enableCap; });
	}

	if (m_stop) {
		av_packet_free(&p);
		return;
	}

	m_queue.push(p);
	m_cond.notify_one();
}

AVPacket *CBlockQue::pop() {
	std::unique_lock<std::mutex> lk(m_mutex);

	if (m_queue.empty()) {
		m_cond.wait_for(lk, std::chrono::milliseconds(40),
		                [this] { return m_stop || !m_queue.empty(); });
		if (m_queue.empty())
			return nullptr;
	}

	if (m_stop)
		return nullptr;

	AVPacket *p = m_queue.front();
	m_queue.pop();
	if (m_wCapDown && m_queue.size() < m_cap / 2) {
		m_wCapDown = false;
		m_cond.notify_one();
	}

	return p;
}

void CBlockQue::clear() {
	std::unique_lock<std::mutex> lk(m_mutex);
	while (m_queue.size()) {
		AVPacket *p = m_queue.front();
		av_packet_free(&p);
		m_queue.pop();
	}
}

void CBlockQue::stop() {
	{
		std::unique_lock<std::mutex> lk(m_mutex);
		m_stop = true;
		m_cond.notify_all();
	}

	usleep(0);
	clear();
}

void CBlockQue::enableCap(bool b) {
	std::unique_lock<std::mutex> lk(m_mutex);
	m_enableCap = b;
	m_cond.notify_one();
}

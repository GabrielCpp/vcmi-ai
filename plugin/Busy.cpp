#include "StdInc.h"
#include "Busy.h"

void Busy::turnStarted()
{
	std::unique_lock lock(mx);
	turn = true;
	cv.notify_all();
}

void Busy::turnEnded()
{
	std::unique_lock lock(mx);
	turn = false;
	cv.notify_all();
}

bool Busy::haveTurn()
{
	std::unique_lock lock(mx);
	return turn;
}

void Busy::stop()
{
	std::unique_lock lock(mx);
	stopped = true;
	cv.notify_all();
}

void Busy::battleUpcoming()
{
	std::unique_lock lock(mx);
	battle = Battle::Upcoming;
	cv.notify_all();
}

void Busy::battleOngoing()
{
	std::unique_lock lock(mx);
	battle = Battle::Ongoing;
	cv.notify_all();
}

void Busy::battleEnding()
{
	std::unique_lock lock(mx);
	battle = Battle::Ending;
	cv.notify_all();
}

void Busy::battleOver()
{
	std::unique_lock lock(mx);
	battle = Battle::None;
	cv.notify_all();
}

void Busy::queryOpened(QueryID query)
{
	if(query == QueryID(-1))
		return;

	std::unique_lock lock(mx);
	openQueries.insert(query);
	cv.notify_all();
}

void Busy::replySent(QueryID query, int request)
{
	std::unique_lock lock(mx);
	replies[request] = query;
}

void Busy::replyConfirmed(int request, bool accepted)
{
	std::unique_lock lock(mx);
	auto found = replies.find(request);
	if(found == replies.end())
		return;

	if(accepted)
		openQueries.erase(found->second);
	else
		logAi->error("Vanguard: the game refused the answer to query %d", found->second.getNum());

	replies.erase(found);
	cv.notify_all();
}

void Busy::visit(bool started)
{
	std::unique_lock lock(mx);
	visits = std::max(0, visits + (started ? 1 : -1));
	cv.notify_all();
}

void Busy::moving(bool ongoing)
{
	std::unique_lock lock(mx);
	heroMoving = ongoing;
	cv.notify_all();
}

bool Busy::free() const
{
	return battle == Battle::None && openQueries.empty() && visits == 0 && !heroMoving;
}

void Busy::waitTillFree()
{
	std::unique_lock lock(mx);
	while(!free())
	{
		if(stopped)
			throw TurnStopped();
		cv.wait_for(lock, std::chrono::milliseconds(10));
	}
	if(stopped)
		throw TurnStopped();
}

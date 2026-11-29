#pragma once

#include "lib/constants/EntityIdentifiers.h"

class TurnStopped : public std::exception
{
public:
	const char * what() const noexcept override
	{
		return "the turn was stopped";
	}
};

class Busy
{
public:
	void turnStarted();
	void turnEnded();
	bool haveTurn();

	void stop();

	void battleUpcoming();
	void battleOngoing();
	void battleEnding();
	void battleOver();

	void queryOpened(QueryID query);
	void replySent(QueryID query, int request);
	void replyConfirmed(int request, bool accepted);

	void visit(bool started);
	void moving(bool ongoing);

	void waitTillFree();

private:
	enum class Battle
	{
		None,
		Upcoming,
		Ongoing,
		Ending
	};

	bool free() const;

	std::mutex mx;
	std::condition_variable cv;
	Battle battle = Battle::None;
	std::set<QueryID> openQueries;
	std::map<int, QueryID> replies;
	int visits = 0;
	bool heroMoving = false;
	bool turn = false;
	bool stopped = false;
};

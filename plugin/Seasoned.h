#pragma once

#include <AIGateway.h>

class Seasoned : public NK2AI::AIGateway
{
public:
	explicit Seasoned(int profile);

	void initGameInterface(std::shared_ptr<Environment> env, std::shared_ptr<CCallback> callback) override;

private:
	int profile;
};

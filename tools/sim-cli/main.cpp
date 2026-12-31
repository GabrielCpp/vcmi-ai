#include "args.h"
#include "breed.h"
#include "guards.h"
#include "inspect.h"
#include "mornings.h"
#include "replay.h"
#include "roll.h"
#include "wave_diag.h"
#include "utility_diag.h"

#include <cstdio>
#include <exception>
#include <string>

int main(int argc, char ** argv)
{
	if(argc < 2)
	{
		std::fprintf(stderr, "usage: vanguard_sim sample|describe|play|replay|breed|roll|mornings|misses|way|strikes|guards|reach ...\n");
		return 2;
	}
	std::string command = argv[1];
	Args args(argc, argv);
	try
	{
		if(command == "sample")
			return sampleCommand(args);
		if(command == "describe")
			return describeCommand(args);
		if(command == "play")
			return playCommand(args);
		if(command == "replay")
			return replayCommand(args);
		if(command == "breed")
			return breedCommand(args);
		if(command == "way")
			return wayCommand(args);
		if(command == "roll")
			return rollCommand(args);
		if(command == "strikes")
			return strikesCommand(args);
		if(command == "mornings")
			return morningsCommand(args);
		if(command == "misses")
			return missesCommand(args);
		if(command == "guards")
			return guardsCommand(args);
		if(command == "reach")
			return reachCommand(args);
		if(command == "wave_diag")
			return waveDiagCommand(args);
		if(command == "utility_diag")
			return utilityDiagCommand(args);
	}
	catch(const std::exception & error)
	{
		std::fprintf(stderr, "%s\n", error.what());
		return 1;
	}
	std::fprintf(stderr, "unknown command %s\n", command.c_str());
	return 2;
}

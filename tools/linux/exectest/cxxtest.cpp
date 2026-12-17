// cxxtest : C++ de Linux arm64 sous linuxhost (exceptions, std::string, iostream, std::thread, std::mutex)
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

static int thrower (int x)
{
	if (x > 2)
		throw std::runtime_error ("trop grand : " + std::to_string (x));
	return x * 2;
}

int main ()
{
	int fails = 0;
	try { thrower (5); fails++; }
	catch (const std::exception &e) { std::cout << "cxxtest : exception attrapée : " << e.what () << std::endl; }
	std::mutex m;
	int total = 0;
	std::vector<std::thread> v;
	for (int i = 1; i <= 4; i++)
		v.emplace_back ([&, i] { std::lock_guard<std::mutex> g (m); total += thrower (i % 3); });
	for (auto &t : v)
		t.join ();
	if (total != 2 + 4 + 0 + 2) fails++;
	std::cout << "cxxtest : total " << total << (fails ? " : ÉCHEC" : " : RÉUSSI") << std::endl;
	return fails;
}

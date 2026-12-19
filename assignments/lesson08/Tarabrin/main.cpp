#include <string>
#include <iostream>

#include "file_reader.cpp"

int main(){
	std::string text;
	std::string path;
	
	std::cout << "путь к файлу: " << std::endl;
	std::getline(std::cin, path);
	
	text = loadTextFile(path);
	std::cout << text << std::endl;
	
	return 0;
}
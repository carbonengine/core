// Copyright © 2025 CCP ehf.

#include "gtest/gtest.h"
#include "CcpCore.h"

#include <filesystem>
#include <fstream>

namespace
{
bool EndsWith( const std::wstring& str, const std::wstring& suffix )
{
	return suffix.length() <= str.length() && str.substr( str.length() - suffix.length() ) == suffix;
}

#if _WIN32
const std::wstring ROOT_PATH = L"C:/";
#else
const std::wstring ROOT_PATH = L"/";
#endif

// The name "tést_日本", spelled with escapes so the test does not depend on
// the encoding of this source file.
// UTF-8 bytes: 't' C3A9 ('é') 's' 't' '_' E697A5 ('日') E69CAC ('本')
const char NON_ASCII_NAME_UTF8[] = "t\xC3\xA9st_\xE6\x97\xA5\xE6\x9C\xAC";
// Code points: 't' U+00E9 's' 't' '_' U+65E5 U+672C
const wchar_t NON_ASCII_NAME_WIDE[] = L"t\x00E9st_\x65E5\x672C";

// Builds dir/<non-ASCII name> in the platform's native encoding, bypassing
// std::filesystem's own wchar_t conversion.
std::filesystem::path NonAsciiPath( const std::filesystem::path& dir )
{
#if _WIN32
	return dir / std::wstring( NON_ASCII_NAME_WIDE );
#else
	return dir / std::string( NON_ASCII_NAME_UTF8 );
#endif
}

}

TEST( CcpFileUtils, CcpGetCurrentWorkingDirectoryIsNotEmpty )
{
	auto path = CcpGetCurrentWorkingDirectory();
	EXPECT_FALSE( path.empty() );
}

TEST( CcpFileUtils, CcpGetAbsolutePathSkipsEmptyPath )
{
	auto path = CcpGetAbsolutePath( L"" );
	EXPECT_TRUE( path.empty() );
}

TEST( CcpFileUtils, CcpGetAbsolutePathResolvesRelativePath )
{
	std::wstring name = L"blah";
	auto path = CcpGetAbsolutePath( name );
	EXPECT_TRUE( EndsWith( path, L"/" + name ) );
}

TEST( CcpFileUtils, CcpGetAbsolutePathRemovesDots )
{
	auto path1 = CcpGetAbsolutePath( L"blah" );
	EXPECT_EQ( path1, CcpGetAbsolutePath( L"./blah" ) );
	EXPECT_EQ( path1, CcpGetAbsolutePath( L"././blah" ) );
}

TEST( CcpFileUtils, CcpGetAbsolutePathRemovesConsequtiveSlashes )
{
	auto path1 = CcpGetAbsolutePath( L"./blah" );
	EXPECT_EQ( path1, CcpGetAbsolutePath( L".//blah" ) );
	EXPECT_EQ( path1, CcpGetAbsolutePath( L".///blah" ) );
}

TEST( CcpFileUtils, CcpGetAbsolutePathProcessesDoubleDots )
{
	auto path = CcpGetAbsolutePath( L"blah" );
	EXPECT_EQ( path, CcpGetAbsolutePath( L"foo/../blah" ) );
}

TEST( CcpFileUtils, CcpGetAbsolutePathResolvesAbsolutePath )
{
	auto path = ROOT_PATH + L"foo";
	EXPECT_EQ( path, CcpGetAbsolutePath( path ) );
}

TEST( CcpFileUtils, CcpGetAbsolutePathIgnoresInvalidDoubleDots )
{
	auto path = ROOT_PATH + L"..";
	EXPECT_EQ( ROOT_PATH, CcpGetAbsolutePath( path ) );
}

class CcpTempFileUtilityTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		std::string name = ::testing::UnitTest::GetInstance()->current_test_info()->name();
		tempFilePath = name.append("_tmp");

		if (exists(tempFilePath))
		{
			ASSERT_FALSE(std::remove(tempFilePath.string().c_str()));
		}

		ASSERT_FALSE(exists(tempFilePath));
	}

	void TearDown() override
	{
		if (exists(tempFilePath))
		{
			ASSERT_FALSE(std::remove(tempFilePath.string().c_str()));
		}

		ASSERT_FALSE(exists(tempFilePath));
	}

	std::filesystem::path tempFilePath;
};

TEST_F(CcpTempFileUtilityTest, CcpGetAbsolutePathResolvesToExistingFile)
{
	const char* checkString = "test string. can\'t possibly have it in another file";

	{
		std::ofstream tempFile( tempFilePath );
		ASSERT_TRUE( tempFile.good() );
		tempFile << checkString;
	}


	auto path = CcpGetAbsolutePath( tempFilePath.wstring());

	{
		std::ifstream tempFile( CW2A( path.c_str() ) );
		EXPECT_TRUE( tempFile.good() );

		std::string contents( ( std::istreambuf_iterator<char>( tempFile ) ), std::istreambuf_iterator<char>() );
		EXPECT_EQ( checkString, contents );
	}
}

TEST_F(CcpTempFileUtilityTest, CcpGetAbsolutePathResolvesToNewFile)
{
	const char* checkString = "different test string. can\'t possibly have it in another file";

	auto path = CcpGetAbsolutePath( tempFilePath.wstring());
	{
		std::ofstream tempFile( tempFilePath );
		ASSERT_TRUE( tempFile.good() );
		tempFile << checkString;
	}

	{
		std::ifstream tempFile( CW2A( path.c_str() ) );
		EXPECT_TRUE( tempFile.good() );

		std::string contents( ( std::istreambuf_iterator<char>( tempFile ) ), std::istreambuf_iterator<char>() );
		EXPECT_EQ( checkString, contents );
	}
}

TEST_F(CcpTempFileUtilityTest, CanOpenFile)
{
	std::ofstream tempFile(tempFilePath);

	ASSERT_TRUE(tempFile.good());
	tempFile.flush();
	tempFile.close();

	const auto fd1 = CcpOpenFile(tempFilePath.wstring().c_str(), CCP_OM_READONLY, CCP_SM_READSHARING);
	ASSERT_GT(fd1, 0);

	const auto fd2 = CcpOpenFile(tempFilePath.wstring().c_str(), CCP_OM_READONLY, CCP_SM_READSHARING);
	ASSERT_GT(fd2, 0);

	ASSERT_FALSE(close(fd1));
	ASSERT_FALSE(close(fd2));
}

TEST_F(CcpTempFileUtilityTest, CanOpenFile_Failure)
{
	const auto fd = CcpOpenFile(tempFilePath.wstring().c_str(), CCP_OM_READONLY, CCP_SM_READSHARING);

	ASSERT_LE(fd, 0);
}

TEST_F(CcpTempFileUtilityTest, CanOpenFileForWriting)
{
	const auto fd = CcpOpenFile(tempFilePath.wstring().c_str(), CCP_OM_READWRITE, CCP_SM_READSHARING);

	ASSERT_GT(fd, 0);
	ASSERT_TRUE(std::filesystem::exists(tempFilePath));

	ASSERT_FALSE(close(fd));
}

TEST_F(CcpTempFileUtilityTest, CanCreateFile)
{
	const auto fd = CcpCreateFile(tempFilePath.wstring().c_str(), CCP_SM_NOSHARING);

	ASSERT_GT(fd, 0);
	ASSERT_TRUE(std::filesystem::exists(tempFilePath));

	ASSERT_FALSE(close(fd));
}

TEST_F(CcpTempFileUtilityTest, CanCreateFile_Failure)
{
	const auto fd = CcpCreateFile(tempFilePath.wstring().c_str(), CCP_SM_NOSHARING);

	ASSERT_GT(fd, 0);
	ASSERT_TRUE(std::filesystem::exists(tempFilePath));

	ASSERT_EQ(CcpCreateFile(tempFilePath.wstring().c_str(), CCP_SM_NOSHARING), -1);

	ASSERT_FALSE(close(fd));
}

TEST_F(CcpTempFileUtilityTest, FileCreationDoesNotTruncateWithoutLock)
{
	const auto fd = CcpCreateFile(tempFilePath.wstring().c_str(), CCP_SM_NOSHARING);
	ASSERT_GT(fd, 0);

	// Insert text into file
	constexpr std::string_view input = "input";
	ASSERT_EQ(write(fd, input.data(), static_cast<unsigned int>(input.length())), input.length());

	// Ensure text exists
	constexpr auto bufferSize = input.length() + 1; // adjust for null termination
	char buffer[bufferSize];
	lseek(fd , 0, SEEK_SET);
	ASSERT_EQ(read(fd, buffer, bufferSize), input.length());
	buffer[bufferSize - 1] = '\0';

	// Ensure text exists after failing to acquire lock
	ASSERT_EQ(CcpCreateFile(tempFilePath.wstring().c_str(), CCP_SM_NOSHARING), -1);
	lseek(fd , 0, SEEK_SET);
	ASSERT_EQ(read(fd, buffer, bufferSize), input.length());

	ASSERT_FALSE(close(fd));
}

TEST(CcpFileUtils, CanGetExecutablePath)
{
	auto path = CcpExecutablePath();
	ASSERT_FALSE(path.empty());
}

TEST_F(CcpTempFileUtilityTest, CcpIsPathExistingFileFindsExistingFile)
{
	std::ofstream(tempFilePath).close();

	EXPECT_TRUE(CcpIsPathExistingFile(tempFilePath.wstring()));

	std::wstring absName;
	EXPECT_TRUE(CcpIsPathExistingFile(tempFilePath.wstring(), absName));
	EXPECT_TRUE(std::filesystem::path(absName).is_absolute());
	EXPECT_TRUE(EndsWith(absName, L"/" + tempFilePath.wstring()));
	EXPECT_EQ(std::wstring::npos, absName.find(L'\\'));
}

TEST_F(CcpTempFileUtilityTest, CcpIsPathExistingFileRejectsMissingFile)
{
	EXPECT_FALSE(CcpIsPathExistingFile(tempFilePath.wstring()));

	std::wstring absName;
	EXPECT_FALSE(CcpIsPathExistingFile(tempFilePath.wstring(), absName));
	EXPECT_TRUE(std::filesystem::path(absName).is_absolute());
	EXPECT_TRUE(EndsWith(absName, L"/" + tempFilePath.wstring()));
}

TEST_F(CcpTempFileUtilityTest, CcpIsPathExistingFileNormalizesAbsoluteName)
{
	std::ofstream(tempFilePath).close();

	std::wstring expected;
	ASSERT_TRUE(CcpIsPathExistingFile(tempFilePath.wstring(), expected));

	std::wstring absName;
	EXPECT_TRUE(CcpIsPathExistingFile(L"./foo/..//" + tempFilePath.wstring(), absName));
	EXPECT_EQ(expected, absName);
}

TEST(CcpFileUtils, CcpIsPathExistingFileRejectsEmptyPath)
{
	EXPECT_FALSE(CcpIsPathExistingFile(L""));

	std::wstring absName = L"unchanged";
	EXPECT_FALSE(CcpIsPathExistingFile(L"", absName));
	EXPECT_EQ(L"unchanged", absName);
}

class CcpTempDirectoryUtilityTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		std::string name = ::testing::UnitTest::GetInstance()->current_test_info()->name();
		tempDirectoryPath = name.append("_tmpdir");

		std::filesystem::remove_all(tempDirectoryPath);
		ASSERT_FALSE(exists(tempDirectoryPath));
	}

	void TearDown() override
	{
		std::filesystem::remove_all(tempDirectoryPath);
		ASSERT_FALSE(exists(tempDirectoryPath));
	}

	std::filesystem::path tempDirectoryPath;
};

TEST_F(CcpTempDirectoryUtilityTest, CcpGetDirectoryContentsListsCorrectlyCasedEntries)
{
	ASSERT_TRUE(std::filesystem::create_directory(tempDirectoryPath));
	ASSERT_TRUE(std::filesystem::create_directory(tempDirectoryPath / "SubDir"));
	std::ofstream(tempDirectoryPath / "lower.txt").close();
	std::ofstream(tempDirectoryPath / "MixedCase.TXT").close();

	std::set<std::wstring> contents;
	CcpGetDirectoryContents(tempDirectoryPath.wstring(), contents);

	const std::set<std::wstring> expected = { L"lower.txt", L"MixedCase.TXT", L"SubDir" };
	EXPECT_EQ(expected, contents);
}

TEST_F(CcpTempDirectoryUtilityTest, CcpGetDirectoryContentsOfEmptyDirectoryIsEmpty)
{
	ASSERT_TRUE(std::filesystem::create_directory(tempDirectoryPath));

	std::set<std::wstring> contents;
	CcpGetDirectoryContents(tempDirectoryPath.wstring(), contents);

	EXPECT_TRUE(contents.empty());
}

TEST_F(CcpTempDirectoryUtilityTest, CcpGetDirectoryContentsOfMissingDirectoryIsEmpty)
{
	std::set<std::wstring> contents;
	CcpGetDirectoryContents(tempDirectoryPath.wstring(), contents);

	EXPECT_TRUE(contents.empty());
}

TEST_F(CcpTempDirectoryUtilityTest, CcpIsPathExistingFileAcceptsDirectory)
{
	ASSERT_TRUE(std::filesystem::create_directory(tempDirectoryPath));

	EXPECT_TRUE(CcpIsPathExistingFile(tempDirectoryPath.wstring()));

	std::wstring absName;
	EXPECT_TRUE(CcpIsPathExistingFile(tempDirectoryPath.wstring(), absName));
}

TEST(CcpFileUtils, NonAsciiTestNameEncodingsAgree)
{
	EXPECT_EQ(std::wstring(NON_ASCII_NAME_WIDE), UTF8ToWide(NON_ASCII_NAME_UTF8));
}

TEST_F(CcpTempDirectoryUtilityTest, CcpIsPathExistingFileHandlesNonAsciiName)
{
	ASSERT_TRUE(std::filesystem::create_directory(tempDirectoryPath));
	std::ofstream(NonAsciiPath(tempDirectoryPath)).close();
	ASSERT_TRUE(std::filesystem::exists(NonAsciiPath(tempDirectoryPath)));

	const std::wstring name = tempDirectoryPath.wstring() + L"/" + NON_ASCII_NAME_WIDE;
	EXPECT_TRUE(CcpIsPathExistingFile(name));

	std::wstring absName;
	EXPECT_TRUE(CcpIsPathExistingFile(name, absName));
	EXPECT_TRUE(EndsWith(absName, L"/" + tempDirectoryPath.wstring() + L"/" + NON_ASCII_NAME_WIDE));
}

TEST_F(CcpTempDirectoryUtilityTest, CcpGetDirectoryContentsListsNonAsciiName)
{
	ASSERT_TRUE(std::filesystem::create_directory(tempDirectoryPath));
	std::ofstream(NonAsciiPath(tempDirectoryPath)).close();

	std::set<std::wstring> contents;
	CcpGetDirectoryContents(tempDirectoryPath.wstring(), contents);

	const std::set<std::wstring> expected = { NON_ASCII_NAME_WIDE };
	EXPECT_EQ(expected, contents);
}

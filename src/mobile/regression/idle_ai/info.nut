/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/*
 * mobile-ui fork: an AI that does nothing. A headless game has no player
 * company, so make_test_save.ps1 starts this AI to get one.
 */

class MobileIdleAI extends AIInfo {
	function GetAuthor()      { return "mobile-ui fork"; }
	function GetName()        { return "MobileIdleAI"; }
	function GetShortName()   { return "MOIA"; }
	function GetDescription() { return "Does nothing; gives the mobile_actions test save a company."; }
	function GetVersion()     { return 1; }
	function GetAPIVersion()  { return "16"; }
	function GetDate()        { return "2026-12-24"; }
	function CreateInstance() { return "MobileIdleAI"; }
	function UseAsRandomAI()  { return false; }
}

RegisterAI(MobileIdleAI());

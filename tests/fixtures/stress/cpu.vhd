library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

package cpu_pkg is
  type alu_op_t is (op_add, op_sub, op_and, op_or);
  type regs_t is array (0 to 7) of std_logic_vector(15 downto 0);
  constant W : natural := 16;
  component reg is
    generic (N : natural := 8);
    port (clk, rst : in std_logic; d : in std_logic_vector(N-1 downto 0); q : out std_logic_vector(N-1 downto 0));
  end component;
end package;

library ieee;
use ieee.std_logic_1164.all;
entity reg is
  generic (N : natural := 8);
  port (clk, rst : in std_logic; d : in std_logic_vector(N-1 downto 0); q : out std_logic_vector(N-1 downto 0));
end entity reg;
architecture rtl of reg is
begin
  process (all)
  begin
    if rising_edge(clk) then
      q <= d when rst = '0' else (others => '0');
    end if;
  end process;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.cpu_pkg.all;
entity alu is
  port (a, b : in std_logic_vector(W-1 downto 0); op : in alu_op_t; y : out std_logic_vector(W-1 downto 0); z : out std_logic);
end entity;
architecture rtl of alu is
  signal r : std_logic_vector(W-1 downto 0);
  alias ra is r(W-1 downto 0);
begin
  with op select r <=
    std_logic_vector(unsigned(a) + unsigned(b)) when op_add,
    std_logic_vector(unsigned(a) - unsigned(b)) when op_sub,
    a and b when op_and,
    a or b when others;
  y <= ra;
  z <= '1' when r = (r'range => '0') else '0';
  assert W > 0 report "W" severity failure;
end architecture;

library ieee;
use ieee.std_logic_1164.all;
use work.cpu_pkg.all;
entity cpu is
  generic (STAGES : natural := 3; USE_ALU : boolean := true);
  port (clk, rst : in std_logic; din : in std_logic_vector(W-1 downto 0); dout : out std_logic_vector(W-1 downto 0); zero : out std_logic);
end entity;
architecture rtl of cpu is
  type pipe_t is array (0 to STAGES) of std_logic_vector(W-1 downto 0);
  signal pipe : pipe_t;
  signal acc, res : std_logic_vector(W-1 downto 0);
  signal op : alu_op_t := op_add;
begin
  pipe(0) <= din;
  stages : for i in 0 to STAGES-1 generate
    signal tmp : std_logic_vector(W-1 downto 0);
  begin
    r_i : reg generic map (N => W) port map (clk => clk, rst => rst, d => pipe(i), q => tmp);
    pipe(i+1) <= tmp;
  end generate;
  g_alu : if USE_ALU generate
    u_alu : entity work.alu(rtl) port map (a => pipe(STAGES), b => acc, op => op, y => res, z => zero);
  elsif not USE_ALU generate
    res <= pipe(STAGES);
  else generate
    res <= (others => '0');
  end generate;
  g_case : case STAGES generate
    when 0 => acc <= (others => '0');
    when others => u_acc : component reg generic map (W) port map (clk, rst, res, acc);
  end generate;
  blk : block is
    signal inner : std_logic_vector(W-1 downto 0);
  begin
    inner <= acc;
    dout <= inner;
  end block blk;
  fsm : process (clk) is
    variable cnt : integer range 0 to 3 := 0;
  begin
    if rising_edge(clk) then
      case cnt is
        when 0 => op <= op_add;
        when 1 => op <= op_sub;
        when others => op <= op_and;
      end case;
      cnt := (cnt + 1) mod 4;
    end if;
  end process fsm;
  postponed assert rst /= 'X' report "rst" severity warning;
end architecture;

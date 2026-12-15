"""Offline interest picker coverage against the authoritative mappings."""
import gzip,json,re,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
class LookCatalogTests(unittest.TestCase):
    def setUp(self):
        self.catalog=json.loads(gzip.decompress((ROOT/'embedded/web/look-catalog.json.gz').read_bytes()))
    def test_full_airline_and_type_coverage(self):
        for kind,filename,pattern in [('airlines','airline_catalog.json',r'[A-Z0-9]{3}'),('types','aircraft_catalog.json',r'[A-Z0-9]{2,4}')]:
            with self.subTest(kind=kind):
                source=json.loads((ROOT/'assets/mappings'/filename).read_text(encoding='utf8'))['icao_map']
                rows=self.catalog[kind]
                self.assertEqual({row[0] for row in rows},{key for key in source if re.fullmatch(pattern,key)})
                self.assertEqual(len(rows),len({row[0] for row in rows}))
                self.assertTrue(all(isinstance(value,str) for row in rows for value in row))
    def test_families_include_variants_and_valid_members(self):
        families={row[0]:row[2] for row in self.catalog['families']}
        self.assertTrue({'B744','B748'}<=set(families['B747']))
        self.assertTrue({'A319','A320','A321','A20N','A21N'}<=set(families['A320']))
        types={row[0] for row in self.catalog['types']}
        self.assertTrue(all(set(members)<=types for members in families.values()))
    def test_categories_are_curated_and_separate(self):
        groups={g['code']:g['types'] for g in self.catalog['categories']}
        self.assertEqual(set(groups),{'large','business','special','helicopters','balloons'})
        self.assertEqual(groups['balloons'],['BALL'])
        self.assertTrue({'R44','EC35','EC45','A139'}<=set(groups['helicopters']))
        self.assertNotIn('E145',groups['helicopters'])
        self.assertNotIn('CLON',groups['helicopters'])
        self.assertTrue(all(len(codes)==len(set(codes)) and all(re.fullmatch('[A-Z0-9]{2,4}',code) for code in codes) for codes in groups.values()))
    def test_searchable_identity_fields(self):
        swiss=next(row for row in self.catalog['airlines'] if row[0]=='SWR')
        self.assertEqual(swiss[2],'LX');self.assertIn('Switzerland',swiss[3])
        a380=next(row for row in self.catalog['types'] if row[0]=='A388')
        self.assertIn('Airbus',a380[2]);self.assertIn('A380',a380[1])
if __name__=='__main__':unittest.main()
